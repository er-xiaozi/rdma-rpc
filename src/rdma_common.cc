#include "rdma_common.h"
#include "logger.h"
#include "rpcprovider.h" // 需要访问 RpcProvider 的方法
#include "rpcheader.pb.h"

#include <iostream>
#include <stdexcept>
#include <arpa/inet.h>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

// --- Helper Functions ---
static void log_rdma_cm_event(rdma_cm_event_type event) {
    std::cout << "[RDMA Event]: " << rdma_event_str(event) << std::endl;
}

static int process_rdma_cm_event(struct rdma_event_channel *echannel,
                                 enum rdma_cm_event_type expected_event,
                                 struct rdma_cm_event **cm_event)
{
    if (rdma_get_cm_event(echannel, cm_event) != 0) {
        perror("rdma_get_cm_event");
        return -1;
    }
    log_rdma_cm_event((*cm_event)->event);
    if ((*cm_event)->event != expected_event) {
        fprintf(stderr, "Unexpected event. Got %s, expected %s\n",
                rdma_event_str((*cm_event)->event), rdma_event_str(expected_event));
        rdma_ack_cm_event(*cm_event);
        return -1;
    }
    return 0;
}

// --- RdmaConnection Class Implementation ---
RdmaConnection::RdmaConnection(struct rdma_cm_id* id, struct rdma_event_channel* ec) : id_(id), ec_(ec)  {
    if (!id_) {
        throw std::runtime_error("rdma_cm_id is null in RdmaConnection constructor");
    }

    // 1. 手动分配保护域(PD)，这是最关键的修正之一
    pd_ = ibv_alloc_pd(id_->verbs);
    if (!pd_) {
        throw std::runtime_error("ibv_alloc_pd failed");
    }

    // 2. 创建完成队列(CQ)
    cq_ = ibv_create_cq(id_->verbs, 64, nullptr, nullptr, 0);
    if (!cq_) {
        throw std::runtime_error("ibv_create_cq failed");
    }

    // 3. 创建队列对(QP)
    struct ibv_qp_init_attr qp_attr = {};
    qp_attr.send_cq = cq_;
    qp_attr.recv_cq = cq_;
    qp_attr.qp_type = IBV_QPT_RC;
    qp_attr.cap.max_send_wr = 32;
    qp_attr.cap.max_recv_wr = 32;
    qp_attr.cap.max_send_sge = 1;
    qp_attr.cap.max_recv_sge = 1;

    if (rdma_create_qp(id_, pd_, &qp_attr) != 0) {
        throw std::runtime_error("rdma_create_qp failed");
    }
    qp_ = id_->qp;

    // 4. 分配并注册内存区域(MR)
    send_region_ = (char*)malloc(BUFFER_SIZE);
    recv_region_ = (char*)malloc(BUFFER_SIZE);
    if (!send_region_ || !recv_region_) {
        throw std::runtime_error("Failed to allocate memory for buffers");
    }

    send_mr_ = ibv_reg_mr(pd_, send_region_, BUFFER_SIZE, IBV_ACCESS_LOCAL_WRITE);
    if (!send_mr_) {
        throw std::runtime_error("ibv_reg_mr for send_region failed");
    }

    recv_mr_ = ibv_reg_mr(pd_, recv_region_, BUFFER_SIZE, IBV_ACCESS_LOCAL_WRITE | IBV_ACCESS_REMOTE_WRITE);
    if (!recv_mr_) {
        throw std::runtime_error("ibv_reg_mr for recv_region failed");
    }
    
    std::cout << "RdmaConnection constructed successfully." << std::endl;
}

RdmaConnection::~RdmaConnection() {
    std::cout << "Destroying RdmaConnection..." << std::endl;
    
    // 资源的销毁顺序与创建顺序相反
    if (recv_mr_) ibv_dereg_mr(recv_mr_);
    if (send_mr_) ibv_dereg_mr(send_mr_);

    if (send_region_) free(send_region_);
    if (recv_region_) free(recv_region_);

    // rdma_destroy_qp 会处理与 id 关联的 qp
    // 但如果 qp 是手动创建的，这里需要 ibv_destroy_qp(qp_);
    // rdma_create_qp 关联了它，所以让 rdma_destroy_id 处理

    if (id_) {
        // rdma_destroy_id会处理qp和可能的其它资源
        rdma_destroy_id(id_);
    }

    if (cq_) ibv_destroy_cq(cq_);
    if (pd_) ibv_dealloc_pd(pd_);

    if (ec_) {
        rdma_destroy_event_channel(ec_);
    }
}

bool RdmaConnection::PostReceive() {
    std::cout<<"PostReceive调用"<<std::endl;
    struct ibv_recv_wr wr, *bad_wr = nullptr;
    struct ibv_sge sge;
    memset(&wr, 0, sizeof(wr));
    wr.wr_id = (uint64_t)this;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    sge.addr = (uint64_t)recv_region_;
    sge.length = BUFFER_SIZE;
    sge.lkey = recv_mr_->lkey;

    if (ibv_post_recv(qp_, &wr, &bad_wr)) {
        perror("ibv_post_recv");
        return false;
    }
    return true;
}

bool RdmaConnection::PostSend(uint32_t len) {
    std::cout<<"PostSend调用"<<std::endl;
    struct ibv_send_wr wr, *bad_wr = nullptr;
    struct ibv_sge sge;
    memset(&wr, 0, sizeof(wr));
    wr.wr_id = (uint64_t)this;
    wr.opcode = IBV_WR_SEND;
    wr.send_flags = IBV_SEND_SIGNALED;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    sge.addr = (uint64_t)send_region_;
    sge.length = len;
    sge.lkey = send_mr_->lkey;

    if (ibv_post_send(qp_, &wr, &bad_wr)) {
        perror("ibv_post_send");
        return false;
    }
    return true;
}

// 服务器端处理逻辑
bool RdmaConnection::PollAndProcessWorkCompletions(RpcProvider* provider) {
    struct ibv_wc wc;
    int n = ibv_poll_cq(cq_, 1, &wc);

    if (n < 0) {
        LOG_ERR("ibv_poll_cq failed, critical error.");
        return false; // 连接出错
    }
    if (n == 0) {
        return true; // 没有事件，继续轮询
    }

    if (wc.status != IBV_WC_SUCCESS) {
        LOG_ERR("RDMA work completion error: %s.", ibv_wc_status_str(wc.status));
        return false; // 连接出错
    }

    if (wc.opcode == IBV_WC_RECV) {
        std::cout << "Server received a message of size " << wc.byte_len << std::endl;
        provider->OnRecv(this, wc.byte_len); // 将处理逻辑回调给 RpcProvider
        
        // 重新提交接收请求，为下一条消息做准备
        if (!PostReceive()) {
            LOG_ERR("Failed to re-post receive buffer.");
            return false;
        }
    } else if (wc.opcode == IBV_WC_SEND) {
        LOG_INFO("RDMA send completed successfully on server.");
    }
    
    return true;
}

// 客户端处理逻辑
bool RdmaConnection::PollAndProcessClientCompletions(std::string& response_data, bool& is_completed) {
    struct ibv_wc wc;
    int n = ibv_poll_cq(cq_, 1, &wc);

    if (n < 0) {
        LOG_ERR("Client: ibv_poll_cq failed.");
        return false;
    }
    if (n == 0) {
        return true; // 没有事件，继续
    }

    if (wc.status != IBV_WC_SUCCESS) {
        LOG_ERR("Client: RDMA work completion error: %s.", ibv_wc_status_str(wc.status));
        return false;
    }

    if (wc.opcode & IBV_WC_RECV) {
        response_data.assign(recv_region_, wc.byte_len);
        is_completed = true;
    } else if (wc.opcode == IBV_WC_SEND) {
        LOG_INFO("Client: RDMA send completed successfully.");
    }

    return true;
}


// --- Global Functions (Simplified) ---

bool InitRdmaContext(RdmaContext* context, const std::string& ip, uint16_t port) {
    struct rdma_event_channel* ec = rdma_create_event_channel();
    if (!ec) { perror("rdma_create_event_channel"); return false; }

    if (rdma_create_id(ec, &context->listener, nullptr, RDMA_PS_TCP)) {
        perror("rdma_create_id for listener");
        rdma_destroy_event_channel(ec);
        return false;
    }
    
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    if (rdma_bind_addr(context->listener, (sockaddr *)&addr)) {
        perror("rdma_bind_addr");
        rdma_destroy_id(context->listener); // listener will destroy ec
        return false;
    }
    
    std::cout << "[RDMA Context]: Initialized successfully." << std::endl;
    return true;
}

RdmaConnection* AcceptConnection(RdmaContext* context) {
    struct rdma_cm_event *cm_event = nullptr;
    struct rdma_cm_id* client_id = nullptr;

    // 循环等待，直到我们成功处理一个CONNECT_REQUEST并建立连接
    while (true) {
        if (rdma_get_cm_event(context->listener->channel, &cm_event) != 0) {
            LOG_ERR("rdma_get_cm_event failed while waiting for connection.");
            return nullptr;
        }

        if (cm_event->event == RDMA_CM_EVENT_CONNECT_REQUEST) {
            client_id = cm_event->id;
            LOG_INFO("Received RDMA_CM_EVENT_CONNECT_REQUEST");
            // 收到请求，跳出循环去处理它
            break; 
        } else {
            // 如果在等待连接时收到其他事件（例如，之前某个连接的断开），记录并忽略
            LOG_INFO("WORN:Ignoring event while waiting for connect request: %s", rdma_event_str(cm_event->event));
            rdma_ack_cm_event(cm_event);
        }
    }

    // 有了一个 CONNECT_REQUEST，开始建立连接
    RdmaConnection* conn = nullptr;
    try {
        conn = new RdmaConnection(client_id);
    } catch (const std::runtime_error& e) {
        LOG_ERR("Failed to create RdmaConnection: %s", e.what());
        rdma_reject(client_id, nullptr, 0);
        rdma_ack_cm_event(cm_event);
        return nullptr;
    }

    struct rdma_conn_param cm_params = {};
    cm_params.rnr_retry_count = 7;
    cm_params.responder_resources = 16;
    if (rdma_accept(client_id, &cm_params) != 0) {
        LOG_ERR("rdma_accept failed");
        delete conn;
        rdma_ack_cm_event(cm_event);
        return nullptr;
    }
    // 确认 CONNECT_REQUEST 事件
    rdma_ack_cm_event(cm_event);

    LOG_INFO("Waiting for RDMA_CM_EVENT_ESTABLISHED...");
    if (rdma_get_cm_event(context->listener->channel, &cm_event) != 0) {
        LOG_ERR("rdma_get_cm_event failed while waiting for ESTABLISHED.");
        delete conn;
        return nullptr;
    }

    if (cm_event->event != RDMA_CM_EVENT_ESTABLISHED) {
        LOG_ERR("Expected ESTABLISHED event, but got %s", rdma_event_str(cm_event->event));
        delete conn;
        rdma_ack_cm_event(cm_event);
        return nullptr;
    }

    // 确认 ESTABLISHED 事件
    rdma_ack_cm_event(cm_event);
    LOG_INFO("Connection fully established.");

    return conn; // 返回一个100%就绪的连接
}

bool StartListener(RdmaContext* context) {
    if (rdma_listen(context->listener, 10)) {
        perror("rdma_listen");
        return false;
    }
    return true;
}

void DestroyRdmaContext(RdmaContext* context) {
    if (context->listener) {
        auto ec = context->listener->channel;
        rdma_destroy_id(context->listener);
        rdma_destroy_event_channel(ec);
    }
}

RdmaConnection* ClientConnect(const std::string& ip, uint16_t port) {
    struct rdma_event_channel* ec = rdma_create_event_channel();
    struct rdma_cm_id* id = nullptr;
    struct rdma_cm_event *cm_event = nullptr;
    RdmaConnection* conn = nullptr;
    struct rdma_conn_param cm_params = {};
    sockaddr_in addr = {};

    if (!ec) {
        perror("rdma_create_event_channel");
        return nullptr;
    }

    if (rdma_create_id(ec, &id, nullptr, RDMA_PS_TCP) != 0) {
        perror("rdma_create_id");
        goto clean_up;
    }

    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    if (rdma_resolve_addr(id, nullptr, (sockaddr*)&addr, 2000) != 0) goto clean_up;
    if (process_rdma_cm_event(ec, RDMA_CM_EVENT_ADDR_RESOLVED, &cm_event) != 0) goto clean_up;
    rdma_ack_cm_event(cm_event);
    cm_event = nullptr; // 重置指针，防止在 clean_up 中重复 ack

    if (rdma_resolve_route(id, 2000) != 0) goto clean_up;
    if (process_rdma_cm_event(ec, RDMA_CM_EVENT_ROUTE_RESOLVED, &cm_event) != 0) goto clean_up;
    rdma_ack_cm_event(cm_event);
    cm_event = nullptr; // 重置

    try {
        conn = new RdmaConnection(id, ec);
        
        // 成功创建 conn 后，id 和 ec 的所有权都转移给了 conn 对象
        id = nullptr;
        ec = nullptr; // 避免在 clean_up 中被错误地释放
    } catch (const std::runtime_error& e) {
        std::cerr << "Connection object creation failed: " << e.what() << std::endl;
        goto clean_up;
    }

    // 现在可以安全地使用 cm_params
    cm_params.rnr_retry_count = 7;
    cm_params.initiator_depth = 16;
    cm_params.responder_resources = 16;
    if (rdma_connect(conn->id_, &cm_params) != 0) {
        perror("rdma_connect");
        goto clean_up;
    }
    if (process_rdma_cm_event(conn->ec_, RDMA_CM_EVENT_ESTABLISHED, &cm_event) != 0) goto clean_up;
    rdma_ack_cm_event(cm_event);
    cm_event = nullptr;
    
    return conn;

clean_up:
    if (cm_event) rdma_ack_cm_event(cm_event);
    
    // 如果 conn 创建成功，它的析构函数会负责清理所有资源(包括id)
    // 如果 conn 未创建成功，则需要手动清理 id
    if (conn) {
        delete conn;
    } else {
        // 如果 conn 未创建成功，我们仍然需要手动清理 id 和 ec
        if (id) rdma_destroy_id(id);
        if (ec) rdma_destroy_event_channel(ec);
    }
    
    if (ec) rdma_destroy_event_channel(ec);
    return nullptr;
}


void Disconnect(RdmaConnection* conn) {
    if (!conn) return;
    std::cout << "Disconnecting and cleaning up connection." << std::endl;
    rdma_disconnect(conn->id_);
    // 在实际应用中，这里应该等待 DISCONNECTED 事件
    delete conn; // 析构函数将负责所有资源的释放
}