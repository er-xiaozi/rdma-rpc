#include <iostream>
#include "mprpcapplication.h"
#include "../user.pb.h"
#include "mprpcchannel.h"

int main(int argc, char **argv)
{
    // 初始化框架 加载配置文件
    MprpcApplication::Init(argc, argv);

    // 演示调用远程发布的rpc方法Login
    fixbug::UserServiceRpc_Stub stub(new MprpcChannel());
    fixbug::LoginRequest request;
    request.set_name("zhang san");
    request.set_pwd("123456");
    // rpc方法的响应
    fixbug::LoginResponse response;
    // 发起同步rpc调用 CallMothed
    stub.Login(nullptr, &request, &response, nullptr);

    // 一次调用完成，读取调用结果
    if ( 0 == response.result().errcode())
    {
        std::cout << "[calluserservice]: rpc login response success : " << response.success() << std::endl;
    }
    else
    {
        std::cout << "[calluserservice]: rpc login response error : " << response.result().errmsg() << std::endl;
    }

    // 演示调用远程发布的rpc方法Register
    fixbug::RegisterRequest req;
    req.set_id(2000);
    req.set_name("mprpc111");
    req.set_pwd("666666");
    fixbug::RegisterResponse rsp;

    // 以同步方式发起调用请求，等待调用结果
    stub.Register(nullptr, &req, &rsp, nullptr);

    // 一次调用完成，读取调用结果
    if ( 0 == rsp.result().errcode())
    {
        std::cout << "[calluserservice]: rpc Register response success : " << rsp.success() << std::endl;
    }
    else
    {
        std::cout << "[calluserservice]: rpc Register response error : " <<rsp.result().errmsg() << std::endl;
    }
    std::cout << "RPC call finished. Press Enter to exit." << std::endl;
    getchar();
    return 0;
}