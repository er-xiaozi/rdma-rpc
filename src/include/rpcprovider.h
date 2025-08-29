#pragma once

#include "google/protobuf/service.h"
#include "rdma_common.h"
#include <memory>
#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpConnection.h>
#include <string>
#include <functional>
#include <iostream>
#include <google/protobuf/descriptor.h>
#include <unordered_map>

// 框架提供的专门服务发布rpc服务的网络对象类
class RpcProvider
{
public:
    // 框架提供给外部使用的，发布方法的接口
    void NotifyService(google::protobuf::Service *service);

    //  当连接收到数据时的回调处理函数
    void OnRecv(RdmaConnection* conn, uint32_t recv_len);

    void Run();
private:

    // service 服务类型信息
    struct ServiceInfo
    {
        google::protobuf::Service *m_service;   // 保存服务对象
        std::unordered_map<std::string, const google::protobuf::MethodDescriptor*> m_methodMap; //保存服务方法
    };

    // 注册成功的服务对象和其服务方法的所有信息
    std::unordered_map<std::string, ServiceInfo> m_serviceMap;

    // 新的socket链接回调
    void OnConnection(const muduo::net::TcpConnectionPtr&);
    // 已建立链接用户的读写事件回调
    void OnMessage(const muduo::net::TcpConnectionPtr&, muduo::net::Buffer*, muduo::Timestamp);
    

    // 新增: RDMA上下文
    RdmaContext m_rdmaContext;

    // HandleConnection现在是事件处理循环
    void HandleConnection(RdmaConnection* conn);
    // 回调函数，现在需要传入连接信息// Closure 的回调操作， 用于序列化rpc的响应和网络发送
    //void SendRpcResponse(const muduo::net::TcpConnectionPtr&, google::protobuf::Message*);
    void SendRpcResponse(RdmaConnection* conn, google::protobuf::Message *response);

};