#set(SRC_LIST calluserservice.cc ../user.pb.cc)
set(SRC_LIST callfriendservice.cc ../friend.pb.cc)

# 查找 Abseil
find_package(absl REQUIRED)
find_package(utf8_range REQUIRED)
if(absl_FOUND)
  message(STATUS "Found Abseil: ${absl_INCLUDE_DIRS}")
  include_directories(${absl_INCLUDE_DIRS})
else()
  message(FATAL_ERROR "Abseil not found. Please install Abseil.")
endif()

add_executable(contumer ${SRC_LIST})
target_link_libraries(contumer
    mprpc
    protobuf
    utf8_range 
    absl::absl_check
    absl::absl_log
    absl::algorithm
    absl::base
    absl::bind_front
    absl::bits
    absl::btree
    absl::cleanup
    absl::cord
    absl::core_headers
    absl::debugging
    absl::die_if_null
    absl::dynamic_annotations
    absl::flags
    absl::flat_hash_map
    absl::flat_hash_set
    absl::function_ref
    absl::hash
    absl::layout
    absl::log_initialize
    absl::log_severity
    absl::memory
    absl::node_hash_map
    absl::node_hash_set
    absl::optional
    absl::span
    absl::status
    absl::statusor
    absl::strings
    absl::synchronization
    absl::time
    absl::type_traits
    absl::utility
    absl::variant
)

