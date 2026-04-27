/**
 * @file jpeg_receiver.h
 * @brief JPEG UDP 接收端接口
 */

#pragma once

#include "jpeg_udp_protocol.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
#include <chrono>

namespace jpeg_udp {

/**
 * @brief 图片重组状态
 *
 * 用于跟踪同一图片序列号的所有分片的接收情况。
 */
struct ImageAssemblyState {
    uint32_t image_seq{0};
    uint16_t total_packets{0};
    uint16_t received_count{0};

    /// 每个分片的数据，索引为 packet_seq，未收到时为空
    std::vector<std::vector<uint8_t>> fragments;

    /// 首个分片到达时间（用于超时检测）
    std::chrono::steady_clock::time_point first_arrival;

    bool is_complete() const {
        return total_packets > 0 && received_count == total_packets;
    }
};

/**
 * @brief 完整帧回调类型
 *
 * 当一帧图片的所有分片均已收到并重组完成时被调用。
 * @param image_seq  图片序列号
 * @param jpeg_data  重组后的完整 JPEG 数据
 */
using FrameCallback = std::function<void(uint32_t image_seq,
                                         std::vector<uint8_t> jpeg_data)>;

/**
 * @brief JPEG 图片 UDP 接收端
 *
 * 用法示例：
 * @code
 *   JpegReceiver receiver(9527);
 *   receiver.set_frame_callback([](uint32_t seq, std::vector<uint8_t> data) {
 *       // 处理完整 JPEG 帧
 *   });
 *   receiver.run();  // 阻塞接收循环
 * @endcode
 */
class JpegReceiver {
public:
    /**
     * @param listen_port  监听端口（默认 DEFAULT_PORT）
     */
    explicit JpegReceiver(uint16_t listen_port = DEFAULT_PORT);
    ~JpegReceiver();

    // 禁止拷贝
    JpegReceiver(const JpegReceiver&) = delete;
    JpegReceiver& operator=(const JpegReceiver&) = delete;

    /**
     * @brief 设置完整帧回调
     *
     * 每当一帧图片的所有分片均收到并通过 CRC 校验后，
     * 此回调将被调用（在调用 run() 的线程中执行）。
     */
    void set_frame_callback(FrameCallback cb) { frame_cb_ = std::move(cb); }

    /**
     * @brief 启动阻塞接收循环
     *
     * 持续接收 UDP 包、解析、重组图片，并在完成时调用回调。
     * 调用 stop() 可退出循环。
     */
    void run();

    /**
     * @brief 请求停止接收循环（线程安全）
     */
    void stop();

    /// 返回已成功重组的图片帧数
    uint32_t received_frame_count() const { return received_frame_count_; }

    /// 返回因 CRC 错误丢弃的包数
    uint32_t crc_error_count() const { return crc_error_count_; }

private:
    /**
     * @brief 解析并处理单个 UDP 数据包
     * @param buf      数据包缓冲区
     * @param buf_len  实际接收到的字节数
     */
    void process_packet(const uint8_t* buf, size_t buf_len);

    /**
     * @brief 检查并清理超时未完成的图片
     */
    void evict_stale_images();

    /**
     * @brief 尝试重组完整图片并触发回调
     */
    void try_deliver(ImageAssemblyState& state);

    int      sock_fd_{-1};
    bool     running_{false};

    FrameCallback frame_cb_;

    /// 正在重组的图片集合，键为图片序列号
    std::unordered_map<uint32_t, ImageAssemblyState> assembly_map_;

    uint32_t received_frame_count_{0};
    uint32_t crc_error_count_{0};
};

} // namespace jpeg_udp
