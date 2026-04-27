cmake_minimum_required(VERSION 3.14)
project(realsence-service LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── 编译选项 ─────────────────────────────────────────────────
add_compile_options(-Wall -Wextra -Wpedantic)

# ── 公共头文件路径 ────────────────────────────────────────────
include_directories(include)

# ── 协议库（发送端 + 接收端，供示例和测试共用）──────────────────
add_library(jpeg_udp_lib STATIC
    src/jpeg_sender.cpp
    src/jpeg_receiver.cpp
)
target_include_directories(jpeg_udp_lib PUBLIC include src)

# ── 发送端示例可执行文件 ──────────────────────────────────────
add_executable(jpeg_sender examples/sender_main.cpp)
target_link_libraries(jpeg_sender PRIVATE jpeg_udp_lib)
target_include_directories(jpeg_sender PRIVATE src)

# ── 接收端示例可执行文件 ──────────────────────────────────────
add_executable(jpeg_receiver examples/receiver_main.cpp)
target_link_libraries(jpeg_receiver PRIVATE jpeg_udp_lib)
target_include_directories(jpeg_receiver PRIVATE src)

# ── 测试 ──────────────────────────────────────────────────────
enable_testing()

# 协议单元测试（不依赖网络，纯逻辑验证）
add_executable(test_protocol tests/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE jpeg_udp_lib)
target_include_directories(test_protocol PRIVATE src)

add_test(NAME protocol_unit_test COMMAND test_protocol)
