/**
 * @file jpeg_sender.cpp
 * @brief JPEG UDP 发送端实现
 */

#include "jpeg_sender.h"
#include <cstring>
#include <stdexcept>
#include <string>

// POSIX socket headers
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace jpeg_udp {

// ─────────────────────────── 构造 / 析构 ───────────────────────────

JpegSender::JpegSender(const std::string& remote_ip,
                       uint16_t remote_port,
                       uint16_t max_payload)
    : max_payload_(max_payload)
{
    // 创建 UDP socket
    sock_fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd_ < 0) {
        throw std::runtime_error("JpegSender: socket() failed: " +
                                 std::string(::strerror(errno)));
    }

    // 连接到远端地址（简化后续 send 调用，不需要每次指定目标）
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(remote_port);
    if (::inet_pton(AF_INET, remote_ip.c_str(), &addr.sin_addr) != 1) {
        ::close(sock_fd_);
        throw std::runtime_error("JpegSender: invalid IP address: " + remote_ip);
    }

    if (::connect(sock_fd_,
                  reinterpret_cast<const sockaddr*>(&addr),
                  sizeof(addr)) < 0)
    {
        ::close(sock_fd_);
        throw std::runtime_error("JpegSender: connect() failed: " +
                                 std::string(::strerror(errno)));
    }
}

JpegSender::~JpegSender() {
    if (sock_fd_ >= 0) {
        ::close(sock_fd_);
    }
}

// ─────────────────────────── 公共接口 ───────────────────────────

void JpegSender::send_jpeg(const uint8_t* jpeg_data, size_t data_size) {
    if (!jpeg_data || data_size == 0) {
        throw std::invalid_argument("JpegSender::send_jpeg: empty data");
    }

    // 计算分片数量
    const uint32_t total = static_cast<uint32_t>(
        (data_size + max_payload_ - 1) / max_payload_);

    if (total > 65535) {
        throw std::invalid_argument("JpegSender::send_jpeg: image too large "
                                    "(exceeds 65535 packets)");
    }

    const uint16_t total_packets = static_cast<uint16_t>(total);
    const uint32_t cur_image_seq = image_seq_++;

    // 构建并发送每个分片
    std::vector<uint8_t> buf(MAX_PACKET_SIZE);

    for (uint16_t seq = 0; seq < total_packets; ++seq) {
        const size_t offset      = static_cast<size_t>(seq) * max_payload_;
        const size_t remaining   = data_size - offset;
        const uint16_t chunk_len = static_cast<uint16_t>(
            remaining < max_payload_ ? remaining : max_payload_);

        size_t pkt_size = build_packet(buf.data(),
                                       cur_image_seq,
                                       seq,
                                       total_packets,
                                       jpeg_data + offset,
                                       chunk_len);

        ssize_t sent = ::send(sock_fd_,
                              buf.data(),
                              static_cast<int>(pkt_size),
                              0);
        if (sent < 0) {
            throw std::runtime_error(
                "JpegSender::send_jpeg: send() failed at packet " +
                std::to_string(seq) + ": " + std::string(::strerror(errno)));
        }
    }
}

// ─────────────────────────── 内部辅助 ───────────────────────────

size_t JpegSender::build_packet(uint8_t*       buf,
                                uint32_t       image_seq,
                                uint16_t       packet_seq,
                                uint16_t       total_packets,
                                const uint8_t* payload,
                                uint16_t       payload_len) const
{
    PacketHeader hdr{};

    // 填写魔数
    std::memcpy(hdr.magic, PROTOCOL_MAGIC, sizeof(PROTOCOL_MAGIC));

    // 填写序号字段（转网络字节序 / 大端）
    hdr.image_seq     = hton32(image_seq);
    hdr.packet_seq    = hton16(packet_seq);
    hdr.total_packets = hton16(total_packets);
    hdr.payload_len   = hton16(payload_len);

    // 计算载荷的 CRC32
    hdr.crc32 = hton32(crc32(payload, payload_len));

    // 将头部和载荷写入 buf
    std::memcpy(buf, &hdr, sizeof(hdr));
    std::memcpy(buf + sizeof(hdr), payload, payload_len);

    return sizeof(hdr) + payload_len;
}

} // namespace jpeg_udp
