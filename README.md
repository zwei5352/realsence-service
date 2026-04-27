# realsence-service

RealSense 相机服务 —— 基于 UDP 的 JPEG 图片序列传输协议（C++17）

将相机采集到的 JPEG 图片通过 UDP 网络实时发送到另一块开发板，接收端重组后即可进行图片识别等处理。

---

## 目录

- [功能特性](#功能特性)
- [协议设计](#协议设计)
- [目录结构](#目录结构)
- [环境要求](#环境要求)
- [编译](#编译)
- [运行示例](#运行示例)
- [API 参考](#api-参考)
- [集成指南](#集成指南)
- [单元测试](#单元测试)

---

## 功能特性

| 特性 | 说明 |
|------|------|
| **防粘连** | 每个 UDP 包携带 8 字节固定魔数，消息边界清晰 |
| **防乱序** | 图片序列号 + 包序列号双重索引，接收端按序号重组，支持任意顺序到达 |
| **数据完整性** | 每个分片独立计算 CRC32，校验失败的包直接丢弃 |
| **大图片支持** | 单包最大载荷 60 000 字节，最多 65 535 包/帧，理论支持约 3.5 GB/帧 |
| **超时清理** | 2 秒内未完成重组的帧自动丢弃，防止内存泄漏 |
| **重复包去重** | 同一分片收到多次只保留第一份 |

---

## 协议设计

### 数据包格式

每个 UDP 数据包由 **22 字节固定头部** 加 **可变长度 JPEG 载荷** 组成：

```
┌─────────────┬──────────────┬──────────┬──────────┬────────────┬─────────┬──────────────────┐
│  魔数 (8B)  │ 图片序列号(4B)│包序列号(2B)│总包数(2B)│载荷长度(2B)│CRC32(4B)│  JPEG 数据(可变)  │
└─────────────┴──────────────┴──────────┴──────────┴────────────┴─────────┴──────────────────┘
```

| 字段 | 大小 | 说明 |
|------|------|------|
| 魔数 | 8 B | 固定为 `"JPEG\x01\x00\x00\x00"`，用于标识协议版本和消息起始 |
| 图片序列号 | 4 B | 每帧图片唯一编号，单调递增（大端序） |
| 包序列号 | 2 B | 当前分片在本帧中的序号，从 0 开始（大端序） |
| 总包数 | 2 B | 本帧图片总分片数（大端序） |
| 载荷长度 | 2 B | 本包 JPEG 数据的实际字节数（大端序） |
| CRC32 | 4 B | 本包 JPEG 数据的 CRC32 校验值（大端序） |
| JPEG 数据 | 可变 | 实际的 JPEG 分片数据 |

> 所有多字节整数字段均使用**大端（网络字节序）**存储。

---

## 目录结构

```
realsence-service/
├── include/
│   └── jpeg_udp_protocol.h   # 协议常量、PacketHeader 结构体、CRC32、字节序工具
├── src/
│   ├── jpeg_sender.h         # JpegSender 类接口
│   ├── jpeg_sender.cpp       # JpegSender 实现（分片、构包、UDP 发送）
│   ├── jpeg_receiver.h       # JpegReceiver 类接口
│   └── jpeg_receiver.cpp     # JpegReceiver 实现（接收、校验、重组、回调）
├── examples/
│   ├── sender_main.cpp       # 发送端完整示例（模拟相机采集，30 fps）
│   └── receiver_main.cpp     # 接收端完整示例（帧回调，含识别逻辑占位符）
├── tests/
│   └── test_protocol.cpp     # 13 个单元测试（纯内存，不依赖网络）
└── CMakeLists.txt
```

---

## 环境要求

| 依赖 | 版本 |
|------|------|
| C++ 编译器 | GCC 8+ / Clang 7+，支持 C++17 |
| CMake | 3.14+ |
| 操作系统 | Linux（使用 POSIX socket API） |

无第三方库依赖，仅使用标准库和 POSIX socket。

---

## 编译

```bash
# 1. 克隆仓库
git clone https://github.com/zwei5352/realsence-service.git
cd realsence-service

# 2. 配置（Release 模式）
cmake -B build -DCMAKE_BUILD_TYPE=Release

# 3. 编译所有目标
cmake --build build

# 编译产物：
#   build/jpeg_sender    ── 发送端可执行文件
#   build/jpeg_receiver  ── 接收端可执行文件
#   build/test_protocol  ── 单元测试可执行文件
```

---

## 运行示例

### 接收端（先启动）

```bash
# 监听默认端口 9527
./build/jpeg_receiver

# 或指定端口
./build/jpeg_receiver 9527
```

### 发送端

```bash
# 发送 30 帧到 192.168.1.100:9527
./build/jpeg_sender 192.168.1.100

# 指定端口和帧数
./build/jpeg_sender 192.168.1.100 9527 100
```

发送端输出示例：

```
[Sender] Target: 192.168.1.100:9527  Frames: 30
[Sender] Sent frame 0  size=30 bytes
[Sender] Sent frame 1  size=30 bytes
...
[Sender] Done. Total frames sent: 30
```

接收端输出示例：

```
[Receiver] Listening on UDP port 9527  (Ctrl-C to quit)
[Receiver] Frame 0  size=30 bytes
[Receiver] Frame 1  size=30 bytes
...
^C
[Receiver] Stopped.
  Frames received : 30
  CRC errors      : 0
```

---

## API 参考

### JpegSender

```cpp
#include "jpeg_sender.h"

// 构造：连接到远端 IP 和端口
jpeg_udp::JpegSender sender("192.168.1.100", 9527);

// 发送一帧 JPEG（自动分片，图片序列号自动递增）
sender.send_jpeg(jpeg_data.data(), jpeg_data.size());

// 查询已发送帧数
uint32_t n = sender.sent_frame_count();
```

| 方法 | 说明 |
|------|------|
| `JpegSender(ip, port, max_payload)` | 创建并连接 UDP socket；`max_payload` 默认 60 000 字节 |
| `send_jpeg(data, size)` | 将 JPEG 数据分片、构包、逐包发送；发送失败抛出 `std::runtime_error` |
| `sent_frame_count()` | 返回已发送帧数 |

---

### JpegReceiver

```cpp
#include "jpeg_receiver.h"

// 构造：绑定监听端口
jpeg_udp::JpegReceiver receiver(9527);

// 设置完整帧回调
receiver.set_frame_callback([](uint32_t seq, std::vector<uint8_t> jpeg) {
    // 在此处理完整 JPEG 帧（识别、保存等）
});

// 启动阻塞接收循环（另起线程调用 stop() 可退出）
receiver.run();

// 查询统计
uint32_t frames = receiver.received_frame_count();
uint32_t errors = receiver.crc_error_count();
```

| 方法 | 说明 |
|------|------|
| `JpegReceiver(port)` | 创建并绑定 UDP socket |
| `set_frame_callback(cb)` | 设置帧完成回调；回调参数为图片序列号和完整 JPEG 字节流 |
| `run()` | 阻塞接收循环，内部有 100 ms 超时轮询以响应 `stop()` |
| `stop()` | 线程安全地请求退出 `run()` |
| `received_frame_count()` | 已成功重组的帧数 |
| `crc_error_count()` | 因 CRC 校验失败被丢弃的包数 |

---

## 集成指南

### 发送端：替换为真实相机采集

在 `examples/sender_main.cpp` 中，将 `generate_dummy_jpeg()` 替换为实际的相机 SDK 调用：

```cpp
// libjpeg 示例
std::vector<uint8_t> jpeg = capture_jpeg_from_camera();
sender.send_jpeg(jpeg.data(), jpeg.size());

// OpenCV 示例
cv::Mat frame;
cap >> frame;
std::vector<uint8_t> jpeg;
cv::imencode(".jpg", frame, jpeg);
sender.send_jpeg(jpeg.data(), jpeg.size());

// Intel RealSense SDK 示例
rs2::frameset frames = pipe.wait_for_frames();
rs2::frame color = frames.get_color_frame();
// 编码为 JPEG 后发送...
```

### 接收端：插入识别逻辑

在 `examples/receiver_main.cpp` 的 `on_frame_received` 回调中添加识别代码：

```cpp
static void on_frame_received(uint32_t image_seq, std::vector<uint8_t> jpeg_data) {
    // 用 OpenCV 解码
    cv::Mat img = cv::imdecode(jpeg_data, cv::IMREAD_COLOR);
    if (img.empty()) return;

    // 运行推理（TensorFlow Lite、ONNX Runtime 等）
    auto results = run_inference(img);

    // 处理识别结果...
}
```

---

## 单元测试

测试不依赖网络，纯内存验证协议逻辑：

```bash
# 运行单元测试
./build/test_protocol

# 或通过 CTest
cd build && ctest --output-on-failure
```

测试覆盖范围：

| 测试用例 | 验证内容 |
|----------|----------|
| `header_size` | `PacketHeader` 结构体严格为 22 字节 |
| `crc32_known_value` | CRC32("123456789") = 0xCBF43926（标准验证向量） |
| `crc32_empty` | 空数据及 nullptr 的处理 |
| `byte_order_roundtrip_16/32` | 字节序转换往返正确 |
| `magic_validation` | 魔数匹配与不匹配的检测 |
| `single_packet_roundtrip` | 单包构建与解析的端到端验证 |
| `multi_packet_reassembly` | 多包分片的完整重组 |
| `out_of_order_reassembly` | 倒序到达的分片仍能正确重组 |
| `duplicate_packet_ignored` | 重复包不影响重组结果 |
| `crc_error_rejected` | 载荷被篡改时 CRC 错误检测 |
| `invalid_magic_rejected` | 魔数错误的包被丢弃 |
| `too_short_packet_rejected` | 过短的包被丢弃 |
