/**
 * @file sender_main.cpp
 * @brief 完整发送端示例（模拟相机采集并通过 UDP 发送 JPEG 图片序列）
 *
 * 编译后使用方式：
 *   ./jpeg_sender <接收端IP> [端口] [帧数]
 *
 * 示例：
 *   ./jpeg_sender 192.168.1.100 9527 100
 */

#include "jpeg_sender.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <cstring>
#include <cstdlib>

// ──────────────────────────────────────────────────────────
// 模拟 JPEG 数据生成（实际应替换为相机 SDK 采集逻辑）
// ──────────────────────────────────────────────────────────

/**
 * @brief 生成一个最小合法的 JPEG 文件（固定尺寸灰度图）
 *
 * 实际使用中请替换为 libjpeg / OpenCV / RealSense SDK 的输出。
 * 这里仅用于演示和测试，生成的字节序列是合法的 1×1 灰度 JPEG。
 */
static std::vector<uint8_t> generate_dummy_jpeg(uint32_t frame_index) {
    // 最小 1×1 灰度 JPEG（SOI + APP0 + DQT + SOF0 + DHT + SOS + EOI）
    // 为了让每帧数据不同，在注释字段插入 frame_index
    static const uint8_t jpeg_template[] = {
        0xFF,0xD8,                          // SOI
        0xFF,0xE0,0x00,0x10,                // APP0 marker + length
        0x4A,0x46,0x49,0x46,0x00,           // "JFIF\0"
        0x01,0x01,                          // version 1.1
        0x00,                               // aspect ratio units (0=no units)
        0x00,0x01,0x00,0x01,               // X/Y density = 1
        0x00,0x00,                          // no thumbnail
        0xFF,0xFE,0x00,0x08,               // COM marker (comment, 8 bytes)
        0x00,0x00,0x00,0x00,               // frame_index placeholder (4 bytes)
        0xFF,0xD9                           // EOI
    };

    std::vector<uint8_t> data(jpeg_template, jpeg_template + sizeof(jpeg_template));

    // 将 frame_index 写入 COM 数据区（大端序）
    uint8_t* p = data.data() + 26;  // 指向 COM 数据区
    p[0] = static_cast<uint8_t>((frame_index >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((frame_index >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((frame_index >>  8) & 0xFF);
    p[3] = static_cast<uint8_t>( frame_index        & 0xFF);

    return data;
}

// ──────────────────────────────────────────────────────────
// main
// ──────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0]
                  << " <remote_ip> [port=" << jpeg_udp::DEFAULT_PORT << "] [frames=30]\n";
        return 1;
    }

    const std::string remote_ip   = argv[1];
    const uint16_t    remote_port = (argc >= 3) ? static_cast<uint16_t>(std::atoi(argv[2]))
                                                 : jpeg_udp::DEFAULT_PORT;
    const uint32_t    frame_count = (argc >= 4) ? static_cast<uint32_t>(std::atoi(argv[3]))
                                                 : 30;

    std::cout << "[Sender] Target: " << remote_ip << ":" << remote_port
              << "  Frames: " << frame_count << "\n";

    try {
        jpeg_udp::JpegSender sender(remote_ip, remote_port);

        for (uint32_t i = 0; i < frame_count; ++i) {
            // ── 1. 采集/生成 JPEG 图片（实际项目中替换为相机 SDK 调用）──
            std::vector<uint8_t> jpeg = generate_dummy_jpeg(i);

            // ── 2. 发送 ──────────────────────────────────────────────────
            sender.send_jpeg(jpeg.data(), jpeg.size());

            std::cout << "[Sender] Sent frame " << i
                      << "  size=" << jpeg.size() << " bytes\n";

            // ── 3. 模拟 30 fps（约 33 ms/帧）────────────────────────────
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }

        std::cout << "[Sender] Done. Total frames sent: "
                  << sender.sent_frame_count() << "\n";
    }
    catch (const std::exception& e) {
        std::cerr << "[Sender] Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
