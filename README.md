运行环境
```
ubuntu 22.04
protobuf
zookeeper-3.8.4
```
### 环境配置
 1、安装protobuf
```
sudo apt-get install g++ git bazel
git clone https://github.com/protocolbuffers/protobuf.git
cd protobuf
mkdir build && cd build
cmake .. -Dprotobuf_BUILD_TESTS=OFF
make -j$(nproc)
sudo make install
protoc --version
```
RDMA配置 soft-iWARP安装
```
sudo apt-get install build-essential libelf-dev cmake
sudo apt-get install libibverbs1 libibverbs-dev librdmacm1  librdmacm-dev rdmacm-utils ibverbs-utils
```
```
sudo modprobe ib_core
sudo modprobe rdma_ucm
sudo modprobe siw
sudo rdma link add siw0 type siw netdev ens192 
sudo rdma link add siw0_lo type siw netdev lo 
ibv_devices
```
安装成功显示结果如下
```
    device                 node GUID
    ------              ----------------
    siw0                020c29fffee457b9
    siw0_lo             020000fffe000000
```
安装zookeeper
- 安装jdk
```
sudo apt install -y openjdk-8-jdk
设置 JAVA_HOME 环境变量
查找 JDK 安装路径 /usr/lib/jvm/java-8-openjdk-amd64
sudo update-alternatives --config java
nano ~/.bashrc
在文件末尾添加：
export JAVA_HOME=/usr/lib/jvm/java-8-openjdk-amd64
export PATH=$JAVA_HOME/bin:$PATH
使配置生效
source ~/.bashrc
echo $JAVA_HOME
```
- zookeeper安装 下载：[Apache 下载镜像](https://www.apache.org/dyn/closer.lua/zookeeper/zookeeper-3.8.4/apache-zookeeper-3.8.4-bin.tar.gz)
```
tar -zxvf apache-zookeeper-3.8.4-bin.tar.gz 
#软连接 #使用cd zookeeper将进入apache-zookeeper-3.8.0-bin/目录
ln -s apache-zookeeper-3.8.0-bin/ zookeeper

#进入配置文件
cd apache-zookeeper-3.8.4-bin
cd conf
vim zoo_sample.cfg
修改dataDir
dataDir=/home/lwj/Desktop/package/apache-zookeeper-3.8.4-bin/data
```
### 编译运行
下载完成后编译
```
sudo cmake .
make
```
配置好RDMA网卡

启动zookeeper
```
cd /home/lwj/Desktop/package/apache-zookeeper-3.8.4-bin/bin
./zkServer.sh start
```
启动RPC
```
cd /home/lwj/Desktop/mprpc-main/bin
./provider -i test.conf
./contumer -i test.conf
```
运行结果
```
lwj@lwj-virtual-machine:~/Desktop/mprpc-main/bin$ ./contumer -i test.conf
rpcserverip:192.168.141.146
rpcserverport:8000
zookeeperip:127.0.0.1
zookeeperport:2181
[rpcchannel]: header_size: 36
[rpcchannel]: rpc_header_str: 
FriendServiceRpcGetFriendsList
[rpcchannel]: service_name: FriendServiceRpc
[rpcchannel]: method_name: GetFriendsList
[rpcchannel]: args_str:�
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1250: Client environment:zookeeper.version=zookeeper C client 3.8.4
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1254: Client environment:host.name=lwj-virtual-machine
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1261: Client environment:os.name=Linux
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1262: Client environment:os.arch=6.8.0-65-generic
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1263: Client environment:os.version=#68~22.04.1-Ubuntu SMP PREEMPT_DYNAMIC Tue Jul 15 18:06:34 UTC 2
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1271: Client environment:user.name=lwj
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1279: Client environment:user.home=/home/lwj
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@log_env@1291: Client environment:user.dir=/home/lwj/Desktop/mprpc-main/bin
2025-08-29 21:54:29,343:20489(0x7a201fe32f80):ZOO_INFO@zookeeper_init_internal@1335: Initiating client connection, host=127.0.0.1:2181 sessionTimeout=30000 watcher=0x5ec1da0c043a sessionId=0 sessionPasswd=<null> context=(nil) flags=0
2025-08-29 21:54:29,344:20489(0x7a201f1ff640):ZOO_INFO@check_events@2987: initiated connection to server 127.0.0.1:2181
2025-08-29 21:54:29,347:20489(0x7a201f1ff640):ZOO_INFO@finalize_session_establishment@2861: session establishment complete on server 127.0.0.1:2181, sessionId=0x1000003db680021, negotiated timeout=30000 
zookeeper_init success!
[RDMA Event]: RDMA_CM_EVENT_ADDR_RESOLVED
[RDMA Event]: RDMA_CM_EVENT_ROUTE_RESOLVED
RdmaConnection constructed successfully.
[RDMA Event]: RDMA_CM_EVENT_ESTABLISHED
2025-08-29 21:54:29,352:20489(0x7a201fe32f80):ZOO_INFO@zookeeper_close@3849: Closing zookeeper sessionId=0x1000003db680021 to 127.0.0.1:2181

2025-08-29 21:54:29,355:20489(0x7a201fe32f80):ZOO_INFO@zookeeper_close@3872: Freeing zookeeper resources for sessionId=0x1000003db680021

[calluserservice]: rpc GetFriendsList response success!
index: 1name: gao yang
index: 2name: liu hong
index: 3name: wang shuo
RPC call finished. Press Enter to exit.
```
另外一个基于muduo网络库的RPC项目(https://github.com/er-xiaozi/mprpc)