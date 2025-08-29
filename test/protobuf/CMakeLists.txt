# 设置 cmake 的最低版本和项目名称
cmake_minimum_required(VERSION 3.0)
project(test)

# 设置可执行文件和库的输出路径
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR})
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR})

# 包含项目源目录
include_directories(${PROJECT_SOURCE_DIR})

# 查找 absl 库
find_package(absl REQUIRED)

# 添加可执行文件（假设你的源文件是 main.cpp）
add_executable(test main.cc)

# 链接 absl 库和 protobuf 库
target_link_libraries(test PRIVATE absl::log_internal absl::strings protobuf)


