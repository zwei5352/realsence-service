/**
 * @file jpeg_receiver.cpp
 * @brief JPEG UDP 接收端实现
 */

#include "jpeg_receiver.h"
#include <cstring>
#include <stdexcept>
#include <iostream>
#include <algorithm>

// POSIX socket headers
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace jpeg_udp {

// ─────────────────────────── 构造 / 析构 ───────────────────────────

JpegReceiver::JpegReceiver(uint16_t listen_port) {
    sock_fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd_ < 0) {
        throw std::runtime_error("JpegReceiver: socket() failed: " +
                                 std::string(::strerror(errno)));
    }

    // 允许端口复用（方便调试/快速重启）
    int opt = 1;
    ::setsockopt(sock_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 设置接收超时（100 ms），以便定期检查 running_ 标志和超时重组状态
    timeval tv{0, 100 * 1000};
    ::setsockopt(sock_fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(listen_port);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (::bind(sock_fd_,
               reinterpret_cast<const sockaddr*>(&addr),
               sizeof(addr)) < 0)
    {
        ::close(sock_fd_);
        throw std::runtime_error("JpegReceiver: bind() failed: " +
                                 std::string(::strerror(errno)));
    }
}

JpegReceiver::~JpegReceiver() {
    stop();
    if (sock_fd_ >= 0) {
        ::close(sock_fd_);
    }
}

// ─────────────────────────── 公共接口 ───────────────────────────

void JpegReceiver::run() {
    running_ = true;

    std::vector<uint8_t> buf(RECV_BUF_SIZE);

    while (running_) {
        ssize_t n = ::recv(sock_fd_, buf.data(), buf.size(), 0);
        if (n > 0) {
            process_packet(buf.data(), static_cast<size_t>(n));
        }
        // n == 0 或 EAGAIN/EWOULDBLOCK（超时）都继续循环
        // 每次循环检查是否有超时需要清理
        evict_stale_images();
    }
}

void JpegReceiver::stop() {
    running_ = false;
}

// ─────────────────────────── 内部实现 ───────────────────────────

void JpegReceiver::process_packet(const uint8_t* buf, size_t buf_len) {
    // 最小包长度检查
    if (buf_len < sizeof(PacketHeader)) {
        std::cerr << "[Receiver] packet too short: " << buf_len << " bytes\n";
        return;
    }

    // 读取头部
    PacketHeader hdr{};
    std::memcpy(&hdr, buf, sizeof(hdr));

    // ① 验证协议魔数
    if (!is_valid_magic(hdr)) {
        std::cerr << "[Receiver] invalid magic, packet discarded\n";
        return;
    }

    // ② 还原网络字节序
    const uint32_t image_seq     = ntoh32(hdr.image_seq);
    const uint16_t packet_seq    = ntoh16(hdr.packet_seq);
    const uint16_t total_packets = ntoh16(hdr.total_packets);
    const uint16_t payload_len   = ntoh16(hdr.payload_len);
    const uint32_t expected_crc  = ntoh32(hdr.crc32);

    // ③ 基本合法性检查
    if (total_packets == 0 || packet_seq >= total_packets) {
        std::cerr << "[Receiver] invalid seq fields: packet_seq=" << packet_seq
                  << " total=" << total_packets << "\n";
        return;
    }
    if (buf_len < sizeof(PacketHeader) + payload_len) {
        std::cerr << "[Receiver] payload_len mismatch\n";
        return;
    }

    // ④ CRC32 校验
    const uint8_t* payload = buf + sizeof(PacketHeader);
    const uint32_t actual_crc = crc32(payload, payload_len);
    if (actual_crc != expected_crc) {
        ++crc_error_count_;
        std::cerr << "[Receiver] CRC32 error: image=" << image_seq
                  << " pkt=" << packet_seq << "\n";
        return;
    }

    // ⑤ 找到或创建重组状态
    auto it = assembly_map_.find(image_seq);
    if (it == assembly_map_.end()) {
        ImageAssemblyState state;
        state.image_seq     = image_seq;
        state.total_packets = total_packets;
        state.fragments.resize(total_packets);
        state.first_arrival = std::chrono::steady_clock::now();

        auto [inserted_it, ok] = assembly_map_.emplace(image_seq, std::move(state));
        it = inserted_it;
        (void)ok;
    }

    ImageAssemblyState& state = it->second;

    // 忽略 total_packets 不一致的包（防御性）
    if (state.total_packets != total_packets) {
        std::cerr << "[Receiver] total_packets mismatch for image " << image_seq << "\n";
        return;
    }

    // ⑥ 存储分片（重复包忽略）
    if (state.fragments[packet_seq].empty()) {
        state.fragments[packet_seq].assign(payload, payload + payload_len);
        ++state.received_count;
    }

    // ⑦ 检查是否全部收到
    if (state.is_complete()) {
        try_deliver(state);
        assembly_map_.erase(it);
    }
}

void JpegReceiver::evict_stale_images() {
    const auto now = std::chrono::steady_clock::now();
    const auto timeout = std::chrono::milliseconds(REASSEMBLY_TIMEOUT_MS);

    for (auto it = assembly_map_.begin(); it != assembly_map_.end(); ) {
        const auto& state = it->second;
        if (now - state.first_arrival > timeout) {
            std::cerr << "[Receiver] timeout: image " << state.image_seq
                      << " received " << state.received_count
                      << "/" << state.total_packets << " packets, discarding\n";
            it = assembly_map_.erase(it);
        } else {
            ++it;
        }
    }
}

void JpegReceiver::try_deliver(ImageAssemblyState& state) {
    // 合并所有分片
    size_t total_size = 0;
    for (const auto& frag : state.fragments) {
        total_size += frag.size();
    }

    std::vector<uint8_t> jpeg_data;
    jpeg_data.reserve(total_size);
    for (const auto& frag : state.fragments) {
        jpeg_data.insert(jpeg_data.end(), frag.begin(), frag.end());
    }

    ++received_frame_count_;

    if (frame_cb_) {
        frame_cb_(state.image_seq, std::move(jpeg_data));
    }
}

} // namespace jpeg_udp
