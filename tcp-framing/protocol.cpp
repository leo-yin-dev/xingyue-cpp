#include "protocol.hpp"

#include <array>
#include <cstring>
#include <stdexcept>

namespace framing {
namespace {

void put_u16(std::vector<uint8_t>& out, std::size_t pos, uint16_t v) {
    out[pos] = static_cast<uint8_t>(v >> 8);
    out[pos + 1] = static_cast<uint8_t>(v);
}

void put_u32(std::vector<uint8_t>& out, std::size_t pos, uint32_t v) {
    out[pos] = static_cast<uint8_t>(v >> 24);
    out[pos + 1] = static_cast<uint8_t>(v >> 16);
    out[pos + 2] = static_cast<uint8_t>(v >> 8);
    out[pos + 3] = static_cast<uint8_t>(v);
}

uint16_t get_u16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t get_u32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

}  // namespace

uint32_t crc32(const uint8_t* data, std::size_t len) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

std::vector<uint8_t> encode(uint8_t type, const uint8_t* payload, std::size_t len) {
    if (len > kMaxPayload) throw std::length_error("payload exceeds kMaxPayload");
    std::vector<uint8_t> out(kHeaderSize + len);
    put_u16(out, 0, kMagic);
    out[2] = kVersion;
    out[3] = type;
    put_u32(out, 4, static_cast<uint32_t>(len));
    put_u32(out, 8, crc32(payload, len));
    if (len != 0) std::memcpy(out.data() + kHeaderSize, payload, len);
    return out;
}

void Decoder::feed(const uint8_t* data, std::size_t len) {
    if (len == 0) return;
    buf_.insert(buf_.end(), data, data + len);
}

void Decoder::compact() {
    if (offset_ > 65536 || offset_ * 2 > buf_.size()) {
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(offset_));
        offset_ = 0;
    }
}

bool Decoder::next(Message& out) {
    for (;;) {
        const std::size_t avail = buf_.size() - offset_;
        if (avail < kHeaderSize) return false;

        const uint8_t* p = buf_.data() + offset_;
        const uint16_t magic = get_u16(p);
        const uint8_t version = p[2];
        const uint32_t len = get_u32(p + 4);
        if (magic != kMagic || version != kVersion || len > kMaxPayload) {
            protocol_error_ = true;
            buf_.clear();
            offset_ = 0;
            return false;
        }
        if (avail < kHeaderSize + len) return false;

        const uint32_t want = get_u32(p + 8);
        const uint32_t got = crc32(p + kHeaderSize, len);
        if (want != got) {
            ++crc_failures_;
            offset_ += kHeaderSize + len;
            compact();
            continue;
        }

        out.type = p[3];
        out.payload.assign(p + kHeaderSize, p + kHeaderSize + len);
        offset_ += kHeaderSize + len;
        compact();
        return true;
    }
}

}  // namespace framing
