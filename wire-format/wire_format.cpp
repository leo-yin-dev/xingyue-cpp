// wire_format.cpp — struct padding, byte order, and real wire bytes.
// build: g++ -std=c++17 -O2 -Wall -Wextra wire_format.cpp -o wire_format
#include <arpa/inet.h>
#include <endian.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint16_t kMagic = 0x5859;   // 'X' 'Y'
constexpr uint32_t kLength = 0x1000;  // 4096
constexpr uint16_t kCrc = 0xBEEF;

struct Header {
    uint16_t magic;
    uint32_t length;
    uint16_t crc;
};

#pragma pack(push, 1)
struct PackedHeader {
    uint16_t magic;
    uint32_t length;
    uint16_t crc;
};
#pragma pack(pop)

static_assert(sizeof(Header) == 12, "unexpected layout");
static_assert(offsetof(Header, magic) == 0);
static_assert(offsetof(Header, length) == 4);
static_assert(offsetof(Header, crc) == 8);
static_assert(sizeof(PackedHeader) == 8, "packed header must be 8 bytes");

void hex_dump(const char* label, const void* data, std::size_t len) {
    const auto* p = static_cast<const unsigned char*>(data);
    std::printf("%-20s:", label);
    for (std::size_t i = 0; i < len; ++i) std::printf(" %02x", p[i]);
    std::printf("  (%zu bytes)\n", len);
}

std::array<uint8_t, 8> serialize(const Header& h) {
    std::array<uint8_t, 8> out{};
    const uint16_t magic = htons(h.magic);
    const uint32_t length = htonl(h.length);
    const uint16_t crc = htons(h.crc);
    std::memcpy(out.data(), &magic, 2);
    std::memcpy(out.data() + 2, &length, 4);
    std::memcpy(out.data() + 6, &crc, 2);
    return out;
}

struct Parsed {
    uint16_t magic;
    uint32_t length;
    uint16_t crc;
};

Parsed parse_wire(const uint8_t* p) {
    uint16_t magic = 0;
    uint32_t length = 0;
    uint16_t crc = 0;
    std::memcpy(&magic, p, 2);
    std::memcpy(&length, p + 2, 4);
    std::memcpy(&crc, p + 6, 2);
    return Parsed{ntohs(magic), ntohl(length), ntohs(crc)};
}

void print_parse(const char* label, const Parsed& v) {
    std::printf("%-20s: magic=0x%04x length=%u crc=0x%04x\n", label, v.magic, v.length, v.crc);
}

}  // namespace

int main() {
    std::printf("sizeof(Header)      = %zu (fields sum to 8)\n", sizeof(Header));
    std::printf("sizeof(PackedHeader)= %zu\n", sizeof(PackedHeader));
    std::printf("offsetof Header     : magic=%zu length=%zu crc=%zu\n",
                offsetof(Header, magic), offsetof(Header, length), offsetof(Header, crc));
    std::printf("offsetof Packed     : magic=%zu length=%zu crc=%zu\n",
                offsetof(PackedHeader, magic), offsetof(PackedHeader, length),
                offsetof(PackedHeader, crc));

    Header h{};
    h.magic = kMagic;
    h.length = kLength;
    h.crc = kCrc;

    std::printf("\n[1] Header in memory (x86-64, little-endian)\n");
    hex_dump("struct memory", &h, sizeof(h));

    std::printf("\n[2] serialize field by field\n");
    const auto wire = serialize(h);
    hex_dump("wire bytes", wire.data(), wire.size());
    print_parse("peer parse(wire)", parse_wire(wire.data()));

    std::printf("\n[3] send() the struct directly, peer reads an 8-byte header\n");
    const auto* raw = reinterpret_cast<const uint8_t*>(&h);
    hex_dump("first 8 bytes", raw, 8);
    print_parse("peer parse(raw)", parse_wire(raw));
    hex_dump("leftover bytes", raw + 8, sizeof(h) - 8);

    std::printf("\n[4] #pragma pack(1): size is right, byte order is still wrong\n");
    PackedHeader p{};
    p.magic = kMagic;
    p.length = kLength;
    p.crc = kCrc;
    hex_dump("packed memory", &p, sizeof(p));
    print_parse("peer parse(packed)", parse_wire(reinterpret_cast<const uint8_t*>(&p)));

    std::printf("\n[5] htonl has no double overload\n");
    const double pi = 3.14;
    std::array<uint8_t, 8> host_bytes{};
    std::memcpy(host_bytes.data(), &pi, 8);
    uint64_t bits = 0;
    std::memcpy(&bits, &pi, 8);
    bits = htobe64(bits);
    std::array<uint8_t, 8> wire_bytes{};
    std::memcpy(wire_bytes.data(), &bits, 8);
    hex_dump("double host bytes", host_bytes.data(), host_bytes.size());
    hex_dump("double wire bytes", wire_bytes.data(), wire_bytes.size());
    return 0;
}
