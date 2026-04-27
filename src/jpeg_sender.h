/**
 * @file jpeg_sender.h
 * @brief JPEG UDP 发送端接口
 */

#pragma once

#include "jpeg_udp_protocol.h"
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>

namespace jpeg_udp {

/**
 * @brief JPEG 图片 UDP 发送端
 *
 * 用法示例：
 * @code
 *   JpegSender sender("192.168.1.100", 9527);
 *   sender.send_jpeg(jpeg_data.data(), jpeg_data.size());
 * @endcode
 */
class JpegSender {
public:
    /**
     * @param remote_ip   接收端 IP 地址
     * @param remote_port 接收端 UDP 端口（默认 DEFAULT_PORT）
     * @param max_payload 每包最大 JPEG 数据字节数（默认 MAX_PAYLOAD_SIZE）
     */
    explicit JpegSender(const std::string& remote_ip,
                        uint16_t remote_port  = DEFAULT_PORT,
                        uint16_t max_payload  = MAX_PAYLOAD_SIZE);

    ~JpegSender();

    // 禁止拷贝
    JpegSender(const JpegSender&) = delete;
    JpegSender& operator=(const JpegSender&) = delete;

    /**
     * @brief 发送一帧 JPEG 图片
     *
     * 函数内部将 JPEG 数据分片，为每片构建带头部的 UDP 包，
     * 然后逐包发送。图片序列号自动递增。
     *
     * @param jpeg_data  JPEG 数据指针
     * @param data_size  JPEG 数据长度（字节）
     * @throws std::runtime_error 发送失败时抛出
     */
    void send_jpeg(const uint8_t* jpeg_data, size_t data_size);

    /// 返回已发送的图片帧数
    uint32_t sent_frame_count() const { return image_seq_; }

private:
    /**
     * @brief 构建单个 UDP 数据包（头部 + 载荷），写入 buf
     * @return 数据包总字节数
     */
    size_t build_packet(uint8_t* buf,
                        uint32_t image_seq,
                        uint16_t packet_seq,
                        uint16_t total_packets,
                        const uint8_t* payload,
                        uint16_t payload_len) const;

    int      sock_fd_{-1};
    uint32_t image_seq_{0};
    uint16_t max_payload_;
};

} // namespace jpeg_udp
