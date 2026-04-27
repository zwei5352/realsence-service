/**
 * @file jpeg_udp_protocol.h
 * @brief UDP JPEG 图片传输协议定义
 *
 * 数据包格式（共 22 字节固定头部）:
 *   [协议头 8B] [图片序列号 4B] [包序列号 2B] [总包数 2B] [有效载荷长度 2B] [CRC32校验 4B] [JPEG数据 可变]
 *
 * 设计要点:
 *   - 固定协议头防止粘连，明确消息边界
 *   - 图片序列号 + 包序列号防止乱序、重复
 *   - CRC32 保证数据完整性
 *   - 分片机制支持大图片传输
 */

#pragma once

#include <cstdint>
#include <cstring>
#include <array>

namespace jpeg_udp {

// ─────────────────────────── 协议常量 ───────────────────────────

/// 固定协议魔数（8 字节）："JPEG" + 版本 0x01 + 3 字节填充 0x00
constexpr uint8_t PROTOCOL_MAGIC[8] = {'J','P','E','G', 0x01, 0x00, 0x00, 0x00};

/// 每个 UDP 包最大有效载荷（JPEG 数据）字节数
/// 设为 60 000 以留足 IP/UDP/协议头开销，避免 IP 层分片
constexpr uint16_t MAX_PAYLOAD_SIZE = 60000;

/// 默认接收端口
constexpr uint16_t DEFAULT_PORT = 9527;

/// 接收缓冲区大小（足够容纳一个完整 UDP 数据包）
constexpr size_t RECV_BUF_SIZE = 65536;

/// 图片重组超时时间（毫秒）：超时后丢弃未完成的图片
constexpr uint32_t REASSEMBLY_TIMEOUT_MS = 2000;

// ─────────────────────────── 头部结构 ───────────────────────────

/**
 * @brief UDP 数据包头部（网络字节序存储，读写时需转换）
 *
 * 字段对齐说明：使用 #pragma pack 确保结构体无填充，
 * 序列化/反序列化时可直接 memcpy。
 */
#pragma pack(push, 1)
struct PacketHeader {
    uint8_t  magic[8];        ///< 协议魔数，固定为 PROTOCOL_MAGIC
    uint32_t image_seq;       ///< 图片序列号（host byte order，发送前转网络序）
    uint16_t packet_seq;      ///< 包在当前图片中的序号，从 0 开始
    uint16_t total_packets;   ///< 当前图片的总包数
    uint16_t payload_len;     ///< 本包 JPEG 数据长度（字节）
    uint32_t crc32;           ///< 本包 JPEG 数据的 CRC32 校验值
};
#pragma pack(pop)

static_assert(sizeof(PacketHeader) == 22, "PacketHeader size must be 22 bytes");

/// 完整数据包最大字节数（头部 + 最大载荷）
constexpr size_t MAX_PACKET_SIZE = sizeof(PacketHeader) + MAX_PAYLOAD_SIZE;

// ─────────────────────────── CRC32 工具 ───────────────────────────

/**
 * @brief 生成 CRC32 查找表（编译期常量）
 */
inline std::array<uint32_t, 256> make_crc32_table() {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int j = 0; j < 8; ++j) {
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        table[i] = c;
    }
    return table;
}

/**
 * @brief 计算数据块的 CRC32 值
 * @param data  数据指针
 * @param len   数据长度（字节）
 * @return CRC32 校验值
 */
inline uint32_t crc32(const uint8_t* data, size_t len) {
    if (!data || len == 0) return 0x00000000u;
    static const auto table = make_crc32_table();
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

// ─────────────────────────── 字节序辅助 ───────────────────────────

/// 主机序 → 网络序（大端）转换，16 位
inline uint16_t hton16(uint16_t v) {
    return static_cast<uint16_t>((v >> 8) | (v << 8));
}

/// 主机序 → 网络序（大端）转换，32 位
inline uint32_t hton32(uint32_t v) {
    return ((v & 0xFF000000u) >> 24) |
           ((v & 0x00FF0000u) >>  8) |
           ((v & 0x0000FF00u) <<  8) |
           ((v & 0x000000FFu) << 24);
}

/// 网络序（大端）→ 主机序转换，16 位
inline uint16_t ntoh16(uint16_t v) { return hton16(v); }

/// 网络序（大端）→ 主机序转换，32 位
inline uint32_t ntoh32(uint32_t v) { return hton32(v); }

/**
 * @brief 验证头部魔数是否匹配
 */
inline bool is_valid_magic(const PacketHeader& hdr) {
    return std::memcmp(hdr.magic, PROTOCOL_MAGIC, sizeof(PROTOCOL_MAGIC)) == 0;
}

} // namespace jpeg_udp
