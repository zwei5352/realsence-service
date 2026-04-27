/**
 * @file receiver_main.cpp
 * @brief 完整接收端示例（接收 UDP JPEG 图片并进行处理）
 *
 * 编译后使用方式：
 *   ./jpeg_receiver [端口]
 *
 * 示例：
 *   ./jpeg_receiver 9527
 */

#include "jpeg_receiver.h"
#include <iostream>
#include <fstream>
#include <csignal>
#include <atomic>
#include <cstdlib>

// ──────────────────────────────────────────────────────────
// 信号处理（Ctrl-C 优雅退出）
// ──────────────────────────────────────────────────────────

static jpeg_udp::JpegReceiver* g_receiver = nullptr;
static std::atomic<bool>       g_stop{false};

static void signal_handler(int /*sig*/) {
    g_stop = true;
    if (g_receiver) {
        g_receiver->stop();
    }
}

// ──────────────────────────────────────────────────────────
// 图片处理回调（替换为实际识别逻辑）
// ──────────────────────────────────────────────────────────

/**
 * @brief 收到完整 JPEG 帧后的处理函数
 *
 * 实际项目中可在此处调用 OpenCV、TensorFlow Lite 等进行图片识别。
 * 此示例将帧数据保存为文件以供验证。
 */
static void on_frame_received(uint32_t image_seq, std::vector<uint8_t> jpeg_data) {
    std::cout << "[Receiver] Frame " << image_seq
              << "  size=" << jpeg_data.size() << " bytes\n";

    // ── 示例：将每帧保存为文件（可按需开启）─────────────────────────
    // std::string filename = "frame_" + std::to_string(image_seq) + ".jpg";
    // std::ofstream ofs(filename, std::ios::binary);
    // if (ofs) {
    //     ofs.write(reinterpret_cast<const char*>(jpeg_data.data()),
    //               static_cast<std::streamsize>(jpeg_data.size()));
    //     std::cout << "[Receiver] Saved: " << filename << "\n";
    // }

    // ── 实际识别逻辑在此插入 ────────────────────────────────────────
    // cv::Mat img = cv::imdecode(jpeg_data, cv::IMREAD_COLOR);
    // if (!img.empty()) {
    //     // run_inference(img);
    // }
}

// ──────────────────────────────────────────────────────────
// main
// ──────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    const uint16_t port = (argc >= 2) ? static_cast<uint16_t>(std::atoi(argv[1]))
                                      : jpeg_udp::DEFAULT_PORT;

    std::cout << "[Receiver] Listening on UDP port " << port << "  (Ctrl-C to quit)\n";

    // 注册信号处理
    std::signal(SIGINT,  signal_handler);
    std::signal(SIGTERM, signal_handler);

    try {
        jpeg_udp::JpegReceiver receiver(port);
        g_receiver = &receiver;

        receiver.set_frame_callback(on_frame_received);

        // 阻塞，直到收到停止信号
        receiver.run();

        std::cout << "\n[Receiver] Stopped.\n"
                  << "  Frames received : " << receiver.received_frame_count() << "\n"
                  << "  CRC errors      : " << receiver.crc_error_count()      << "\n";
    }
    catch (const std::exception& e) {
        std::cerr << "[Receiver] Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
