# 当前文件夹的所有文件放入SRC_LIST
#aux_source_directory(. SRC_LIST)


set(SRC_LIST 
    mprpcapplication.cc 
    mprpcconfig.cc 
    rpcheader.pb.cc 
    rpcprovider.cc 
    mprpcchannel.cc 
    mprpccontroller.cc
    logger.cc
    zookeeperutil.cc
    rdma_common.cc)
# 生成静态库
add_library(mprpc ${SRC_LIST})
# 为 mprpc 目标添加编译定义 THREADED
target_compile_definitions(mprpc PRIVATE THREADED)
target_link_libraries(mprpc muduo_net muduo_base pthread zookeeper_mt ibverbs rdmacm)