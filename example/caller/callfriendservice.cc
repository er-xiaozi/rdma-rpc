#include <iostream>
#include "mprpcapplication.h"
#include "../friend.pb.h"

int main(int argc, char **argv)
{
    // 初始化框架 加载配置文件
    MprpcApplication::Init(argc, argv);

    // 演示调用远程发布的rpc方法Login
    fixbug::FriendServiceRpc_Stub stub(new MprpcChannel());
    fixbug::GetFriendsListRequest request;
    request.set_userid(1000);

    // rpc方法的响应
    fixbug::GetFriendsListResponse response;
    // 发起同步rpc调用 CallMothed
    MprpcController controller;
    stub.GetFriendsList(&controller, &request, &response, nullptr);

    if (controller.Failed())
    {
        std::cout << controller.ErrorText() << std::endl;
    }
    else
    {
        // 一次调用完成，读取调用结果
        if (0 == response.result().errcode())
        {
            std::cout << "[calluserservice]: rpc GetFriendsList response success!" << std::endl;
            int size = response.friends_size();
            for (int i = 0; i < size; ++i)
            {
                std::cout << "index: " << (i + 1) << "name: " << response.friends(i) << std::endl;
            }
        }
        else
        {
            std::cout << "[calluserservice]: rpc GetFriendsList response error : " << response.result().errmsg() << std::endl;
        }
    }
    std::cout << "RPC call finished. Press Enter to exit." << std::endl;
    getchar();
    return 0;
}