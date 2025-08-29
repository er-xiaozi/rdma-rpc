#设置cmake的最低版本和项目名称
cmake_minimum_required(VERSION 3.0)
project(mprpc)

set(CMAKE_BUILD_TYPE "Debug")

#设置项目可执行文件的输出路径
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin)
#设置项目库文件的输出路径
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/lib)

find_package(absl REQUIRED)

#头文件的搜索路径 -I
include_directories(${PROJECT_SOURCE_DIR}/src/include)
include_directories(${PROJECT_SOURCE_DIR}/example)
include_directories(/usr/local/include/zookeeper)
#项目库文件搜索路径 -L
link_directories(${PROJECT_SOURCE_DIR}/lib)
link_directories(/usr/local/lib) # 添加这一行，确保能找到 Abseil 库

add_subdirectory(src)
add_subdirectory(example)