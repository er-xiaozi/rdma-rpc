#include "rpcprovider.h"
#include "mprpcapplication.h"
#include "rpcheader.pb.h"
#include "logger.h"
#include "zookeeperutil.h"



// 框架提供给外部使用的，发布方法的接口
void RpcProvider::NotifyService(google::protobuf::Service *service)
{
    ServiceInfo service_info;
    
    const google::protobuf::ServiceDescriptor *pserviceDesc = service->GetDescriptor();
    // 获取服务的名字
    //std::string service_name = std::string(pserviceDesc->name());
    std::string service_name(pserviceDesc->name());

    //std::string_view service_name_view = pserviceDesc->name();
    //std::string service_name(service_name_view.data(), service_name_view.size());
    // 获取服务对象service的方法数量
    int methodCnt = pserviceDesc->method_count();

    //std::cout << "[RpcProvider]: service_name: " << service_name <<std::endl;
    LOG_INFO("service_name:%s", service_name.c_str());

    for(int i = 0; i < methodCnt; ++i)
    {
        // 获取服务对象指定下标的服务方法的描述（抽象描述）
        const google::protobuf::MethodDescriptor* pmethodDesc = pserviceDesc->method(i);
        std::string method_name(pmethodDesc->name());
        service_info.m_methodMap.insert({method_name, pmethodDesc});

        //std::cout << "[RpcProvider]: method_name: "<< method_mane <<std::endl;
        LOG_INFO("method_name:%s", method_name.c_str());
    }
    service_info.m_service = service;
    m_serviceMap.insert({service_name, service_info});
}

void RpcProvider::Run()
{
    std::string ip = MprpcApplication::GetInstance().GetConfig().Load("rpcserverip");
    uint16_t port = atoi(MprpcApplication::GetInstance().GetConfig().Load("rpcserverport").c_str());
    
    // 1. 初始化RDMA资源并开始监听
    if (!InitRdmaContext(&m_rdmaContext, ip, port)) {
        LOG_ERR("Failed to initialize RDMA context");
        return;
    }

    // 把当前rpc节点上要发布的服务全部注册到zk上面, 让rpc client可以从zk上发现服务
    ZkClient zkCli;
    zkCli.Start();
    for(auto &sp :m_serviceMap)
    {
        std::string service_path = "/" + sp.first;
        zkCli.Create(service_path.c_str(), nullptr, 0);
        for(auto &mp : sp.second.m_methodMap)
        {
            std::string method_path  = service_path + "/" +mp.first;
            char method_path_data[128] = {0};
            sprintf(method_path_data, "%s:%d", ip.c_str(), port);       //ZOO_EPHEMERAL 临时节点
            zkCli.Create(method_path.c_str(), method_path_data, strlen(method_path_data), ZOO_EPHEMERAL);
        }
    }

    if (!StartListener(&m_rdmaContext)) {
        std::cout<<"[rpcprovider]:Failed to start RDMA listener" <<std::endl;
        LOG_ERR("Failed to start RDMA listener");
        return;
    }
    std::cout << "RpcProvider start service at ip:"<< ip <<" port:"<< port <<std::endl;

    struct rdma_cm_event *cm_event = nullptr;
    // 3. 循环接受新连接并创建线程处理
     while (true) {
        // AcceptConnection 现在会阻塞，直到一个连接被完整地建立
        RdmaConnection* conn = AcceptConnection(&m_rdmaContext);
        if (conn) {
            std::cout << "Accepted and established a new RDMA connection." << std::endl;
            // 只有在连接完全就绪后，才为其启动处理线程
            std::thread t(&RpcProvider::HandleConnection, this, conn);
            t.detach();
        } else {
            LOG_ERR("Failed to accept a new connection. Exiting listener loop.");
            break; // 如果接受连接失败，可能发生了严重错误，退出循环
        }
    }
}

void RpcProvider::HandleConnection(RdmaConnection* conn)
{
    // 1. 为这个新连接提交第一个接收工作请求
    if (!conn->PostReceive()) {
        LOG_ERR("Initial PostReceive failed for a new connection.");
        Disconnect(conn);
        return;
    }
    std::cout << "[SERVER] HandleConnection thread started for conn " << conn << "." << std::endl;

    // 2. 事件处理主循环
    while (conn->PollAndProcessWorkCompletions(this)) {
        // 循环将持续进行，直到PollAndProcessWorkCompletions返回false
        // 可以加入短暂休眠以降低CPU占用率，或者使用完成通道进行阻塞
        // usleep(1000); // 例如
    }

    // 3. 退出循环，清理连接资源
    LOG_INFO("Closing RDMA connection and cleaning up resources.");
    Disconnect(conn);
}

// 这是被 PollAndProcessWorkCompletions 回调的函数
void RpcProvider::OnRecv(RdmaConnection* conn, uint32_t recv_len)
{
    std::cout<<"OnRecv调用" << std::endl;
    std::string recv_buf(conn->recv_region_, recv_len);

    // ... (您原来在 IBV_WC_RECV case 中的所有RPC消息解析和处理逻辑)
    // a. 解析协议头长度 (前4个字节)
    uint32_t header_size = 0;
    recv_buf.copy((char*)&header_size, 4, 0);

    // b. 根据头长度，反序列化RPC元数据
    std::string rpc_header_str = recv_buf.substr(4, header_size);
    mprpc::RpcHeader rpcHeader;
    std::string service_name;
    std::string method_name;
    uint32_t args_size;
    if(rpcHeader.ParseFromString(rpc_header_str))
    {
        service_name = rpcHeader.service_name();
        method_name = rpcHeader.method_name();
        args_size = rpcHeader.args_size();
    }
    else
    {
        LOG_ERR("rpc_header_str parse error!");
        return;
    }

     // c. 解析RPC方法参数
    std::string args_str = recv_buf.substr(4 + header_size, args_size);

    // d. 查找服务和方法
    auto it = m_serviceMap.find(service_name);
    if (it == m_serviceMap.end()) {
        LOG_ERR("%s is not a registered service!", service_name.c_str());
    }
    auto mit = it->second.m_methodMap.find(method_name);
    if (mit == it->second.m_methodMap.end()) {
        LOG_ERR("%s:%s is not a registered method!", service_name.c_str(), method_name.c_str());
    }

    google::protobuf::Service *service = it->second.m_service;
    const google::protobuf::MethodDescriptor *method = mit->second;

    // e. 创建请求和响应对象，并反序列化请求参数
    google::protobuf::Message *request = service->GetRequestPrototype(method).New();
    if (!request->ParseFromString(args_str)) {
        LOG_ERR("Request parse error!");
        delete request;
    }
    google::protobuf::Message *response = service->GetResponsePrototype(method).New();

    // f. 调用本地方法
    // 创建一个Closure，绑定SendRpcResponse回调，并将RDMA连接和response对象传进去
    // 当本地方法执行完毕后，这个Closure会被调用，从而发送响应
    google::protobuf::Closure *done = 
        google::protobuf::NewCallback<RpcProvider, RdmaConnection*, google::protobuf::Message*>(
            this, &RpcProvider::SendRpcResponse, conn, response);

    service->CallMethod(method, nullptr, request, response, done);
}


// Closure 的回调操作， 用于序列化rpc的响应和网络发送
void RpcProvider::SendRpcResponse(RdmaConnection *conn, google::protobuf::Message *response)
{
    std::unique_ptr<google::protobuf::Message> response_guard(response);
    
    std::string response_str;
    if (response->SerializeToString(&response_str)) {
        if (response_str.size() <= BUFFER_SIZE) {
            memcpy(conn->send_region_, response_str.c_str(), response_str.size());
            if (!conn->PostSend(response_str.size())) { // 调用 conn 的方法
                LOG_ERR("PostSend failed when trying to send response.");
            }
        } else {
            LOG_ERR("Response size (%zu) is larger than buffer size (%d)!", response_str.size(), BUFFER_SIZE);
        }
    } 
    else 
    {
        LOG_ERR("Failed to serialize RPC response!");
    }
}