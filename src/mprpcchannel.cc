#include "mprpcchannel.h"
#include "rpcheader.pb.h"
#include "mprpcapplication.h"
#include "mprpccontroller.h"
#include "zookeeperutil.h"
#include "rdma_common.h"
#include <string>
#include <sys/types.h>          
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h> //maybe not use
#include <chrono>

#include <error.h>
/*
1、rpc请求的数组组装 数据的序列化
2、发送rpc请求 wait
3、接收rpc响应
4、响应的反序列化
*/

static std::map<std::string, RdmaConnection*> connection_cache; // 简单的连接缓存

// header_size + service_name method_name args_size + args
void MprpcChannel::CallMethod(const google::protobuf::MethodDescriptor* method,
                          google::protobuf::RpcController* controller, 
                          const google::protobuf::Message* request,
                          google::protobuf::Message* response, 
                          google::protobuf::Closure* done)
{
    // 找到方法对应的服务描述
    const google::protobuf::ServiceDescriptor* sd = method->service();
    std::string service_name(sd->name());
    std::string method_name(method->name());

    // 获取参数的序列化字符串长度(反序列化)
    uint32_t args_size = 0;
    std::string args_str;
    if(request->SerializePartialToString(&args_str))
    {
        args_size = args_str.size();
    }
    else
    {
        controller->SetFailed("[rpcchannel]: serlize request error!");
        return;
    }

    // 定义rpc请求header（序列化）
    mprpc::RpcHeader rpcHeader;
    rpcHeader.set_service_name(service_name);
    rpcHeader.set_method_name(method_name);
    rpcHeader.set_args_size(args_size);

    uint32_t header_size = 0;
    std::string rpc_header_str;
    if(rpcHeader.SerializePartialToString(&rpc_header_str))
    {
        header_size = rpc_header_str.size();
    }
    else
    {
        controller->SetFailed("[rpcchannel]: serialize rpc header error!");
        return;
    }

    // 组织待发送的rpc请求的字符串
    std::string send_rpc_str;
    // 起始位置写四个字节
    send_rpc_str.insert(0, std::string((char*)&header_size, 4)); // header_size
    send_rpc_str += rpc_header_str;
    send_rpc_str += args_str;

    std::cout <<"[rpcchannel]: header_size: "<< header_size << std::endl;
    std::cout <<"[rpcchannel]: rpc_header_str: "<< rpc_header_str << std::endl;
    std::cout <<"[rpcchannel]: service_name: "<< service_name << std::endl;
    std::cout <<"[rpcchannel]: method_name: "<< method_name << std::endl;
    std::cout <<"[rpcchannel]: args_str: "<< args_str << std::endl;

    // 读取配置文件rpcserver的信息
    // std::string ip = MprpcApplication::GetInstance().GetConfig().Load("rpcserverip");
    // uint16_t port = atoi(MprpcApplication::GetInstance().GetConfig().Load("rpcserverport").c_str());
    
    // 从zk上查
    ZkClient zkCli;
    zkCli.Start();
    //  /UserServiceRpc/Login
    std::string method_path = "/" + service_name + "/" + method_name;
    std::string host_data = zkCli.GetData(method_path.c_str());
    if(host_data == "")
    {
        controller->SetFailed(method_path + " is not exist!");
        return;
    }
    int idx = host_data.find(":");
    if(idx == -1)
    {
        controller->SetFailed(method_path + " address is invalid!");
        return;
    }
    std::string ip = host_data.substr(0, idx);
    uint16_t port = atoi(host_data.substr(idx+1, host_data.size()-idx).c_str());

    // 建立或复用连接
    std::string server_addr = ip + ":" + std::to_string(port);
    RdmaConnection* conn = nullptr;
    if (connection_cache.count(server_addr)) {
        conn = connection_cache[server_addr];
    } else {
        conn = ClientConnect(ip, port);
        if (!conn) {
            controller->SetFailed("RDMA connect error!");
            return;
        }
        connection_cache[server_addr] = conn;
    }

    // 在发送前，先提交一个接收请求，准备接收服务器的响应
    if (!conn->PostReceive()) {
        controller->SetFailed("RDMA post receive failed!");
        return;
    }

    // 将序列化数据拷贝到RDMA的发送缓冲区
    if (send_rpc_str.size() > BUFFER_SIZE) {
        controller->SetFailed("Message too large for RDMA buffer!");
        return;
    }
    memcpy(conn->send_region_, send_rpc_str.c_str(), send_rpc_str.size());

    // 发送RPC请求
    if (!conn->PostSend(send_rpc_str.size())) {
        controller->SetFailed("RDMA send error!");
        return;
    }

    bool response_received = false;
    std::string response_data;

    // 设置一个超时，防止无限等待
    auto start_time = std::chrono::steady_clock::now();
    auto timeout = std::chrono::seconds(5); // 5秒超时

    while (!response_received) {
        if (!conn->PollAndProcessClientCompletions(response_data, response_received)) {
            controller->SetFailed("RDMA poll_cq failed during waiting for response!");
            return;
        }

        if (std::chrono::steady_clock::now() - start_time > timeout) {
            controller->SetFailed("RPC call timed out!");
            return;
        }
    }

    // 从接收缓冲区反序列化响应数据
    if (!response->ParseFromString(response_data)) {
        controller->SetFailed("Failed to parse RDMA response!");
        return;
    }
}