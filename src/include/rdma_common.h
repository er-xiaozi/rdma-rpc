#pragma once

#include <infiniband/verbs.h>
#include <rdma/rdma_cma.h>
#include <string>
#include <vector>
#include <thread>
#include <mutex>

class RpcProvider;

const int BUFFER_SIZE = 1024 * 16; // 16 KB

// 封装一个RDMA连接所需的所有资源，并管理其生命周期
class RdmaConnection {
public:
    // 构造函数：为新的连接创建所有必要的RDMA资源
    explicit RdmaConnection(struct rdma_cm_id* id, struct rdma_event_channel* ec = nullptr);

    // 析构函数：安全地释放所有RDMA资源
    ~RdmaConnection();

    // 提交一个接收工作请求
    bool PostReceive();

    // 提交一个发送工作请求
    bool PostSend(uint32_t len);
    
    // 服务器端轮询并处理完成事件。
    // 返回 false 表示连接出错或应关闭。
    bool PollAndProcessWorkCompletions(RpcProvider* provider);

    // 客户端轮询并处理完成事件。
    // 返回 false 表示连接出错, 返回 true 表示轮询成功（无论是否收到响应）
    bool PollAndProcessClientCompletions(std::string& response_data, bool& is_completed);


    // 禁止拷贝和赋值，因为这个类管理着裸指针资源
    RdmaConnection(const RdmaConnection&) = delete;
    RdmaConnection& operator=(const RdmaConnection&) = delete;

    // 公共成员，方便外部访问 (在更严格的设计中可能会使用getter)
    struct rdma_cm_id* id_ = nullptr;
    struct ibv_pd* pd_ = nullptr;
    struct ibv_cq* cq_ = nullptr;
    struct ibv_qp* qp_ = nullptr;
    
    struct ibv_mr* send_mr_ = nullptr;
    struct ibv_mr* recv_mr_ = nullptr;

    char* send_region_ = nullptr;
    char* recv_region_ = nullptr;

    struct rdma_event_channel* ec_ = nullptr;
};

// 服务端上下文，现在变得非常简单
struct RdmaContext {
    struct rdma_cm_id* listener = nullptr;
};

// 函数声明保持不变，但其内部实现将被彻底改变
RdmaConnection* ClientConnect(const std::string& ip, uint16_t port);
void Disconnect(RdmaConnection* conn);

bool InitRdmaContext(RdmaContext* context, const std::string& ip, uint16_t port);
void DestroyRdmaContext(RdmaContext* context);
bool StartListener(RdmaContext* context);
RdmaConnection* AcceptConnection(RdmaContext* context);