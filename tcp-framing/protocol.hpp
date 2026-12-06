#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace framing {

constexpr uint16_t kMagic = 0x5859;      // 'X' 'Y'
constexpr uint8_t kVersion = 1;
constexpr std::size_t kHeaderSize = 12;  // magic 2 + version 1 + type 1 + length 4 + crc32 4
constexpr uint32_t kMaxPayload = 1u << 20;

struct Message {
    uint8_t type = 0;
    std::vector<uint8_t> payload;
};

uint32_t crc32(const uint8_t* data, std::size_t len);

std::vector<uint8_t> encode(uint8_t type, const uint8_t* payload, std::size_t len);

class Decoder {
public:
    void feed(const uint8_t* data, std::size_t len);
    bool next(Message& out);

    std::size_t buffered() const { return buf_.size() - offset_; }
    uint64_t crc_failures() const { return crc_failures_; }
    bool protocol_error() const { return protocol_error_; }

private:
    void compact();

    std::vector<uint8_t> buf_;
    std::size_t offset_ = 0;
    uint64_t crc_failures_ = 0;
    bool protocol_error_ = false;
};

}  // namespace framing
