#pragma once

#include "mprpcconfig.h"
#include "mprpcchannel.h"
#include "mprpccontroller.h"

// mprpc初始化类   单例
class MprpcApplication
{
public:
    static void Init(int argc, char **argv);
    static MprpcApplication& GetInstance();
    static MprpcConfig& GetConfig();
private:
    static MprpcConfig m_config;

    MprpcApplication(){} // 构造函数私有化：禁止外部直接创建对象（只能通过 GetInstance 获取）
    MprpcApplication(const MprpcApplication&) = delete; // 禁用拷贝构造
    MprpcApplication(MprpcApplication&&) = delete;  // 禁用移动构造
};