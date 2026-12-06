#include "protocol.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

std::vector<uint8_t> make_payload(std::size_t n, uint32_t seed) {
    std::vector<uint8_t> p(n);
    for (std::size_t i = 0; i < n; ++i) {
        seed = seed * 1664525u + 1013904223u;
        p[i] = static_cast<uint8_t>(seed >> 24);
    }
    return p;
}

std::size_t drain(framing::Decoder& d) {
    std::size_t count = 0;
    framing::Message m;
    while (d.next(m)) ++count;
    return count;
}

int connect_to(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void tcp_case(const std::vector<uint8_t>& stream, bool one_byte, const char* label) {
    int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind");
        ::close(lfd);
        return;
    }
    ::listen(lfd, 4);
    socklen_t alen = sizeof(addr);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &alen);

    std::fflush(stdout);
    pid_t pid = ::fork();
    if (pid == 0) {
        ::close(lfd);
        int fd = connect_to(ntohs(addr.sin_port));
        if (fd < 0) _exit(1);
        std::size_t off = 0;
        while (off < stream.size()) {
            const std::size_t n = one_byte ? 1 : stream.size() - off;
            ssize_t w = ::send(fd, stream.data() + off, n, MSG_NOSIGNAL);
            if (w <= 0) break;
            off += static_cast<std::size_t>(w);
        }
        ::close(fd);
        _exit(0);
    }

    int c = ::accept(lfd, nullptr, nullptr);
    framing::Decoder d;
    std::size_t got = 0;
    uint8_t buf[4096];
    for (;;) {
        ssize_t n = ::recv(c, buf, sizeof(buf), 0);
        if (n > 0) {
            d.feed(buf, static_cast<std::size_t>(n));
            got += drain(d);
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            break;
        }
    }
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
    std::printf("tcp %-7s : decoded=%zu crc_failures=%llu\n",
                label, got, static_cast<unsigned long long>(d.crc_failures()));
}

}  // namespace

int main() {
    constexpr int kMessages = 1000;
    std::vector<uint8_t> stream;
    std::size_t min_payload = 1000000;
    std::size_t max_payload = 0;
    uint32_t seed = 12345;

    for (int i = 0; i < kMessages; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const std::size_t n = 10 + (seed % 991);
        auto payload = make_payload(n, seed);
        auto frame = framing::encode(static_cast<uint8_t>(i & 0xFF), payload.data(), payload.size());
        stream.insert(stream.end(), frame.begin(), frame.end());
        if (n < min_payload) min_payload = n;
        if (n > max_payload) max_payload = n;
    }

    std::printf("messages=%d payload=%zu..%zu bytes=%zu\n",
                kMessages, min_payload, max_payload, stream.size());

    {
        framing::Decoder d;
        d.feed(stream.data(), stream.size());
        const std::size_t got = drain(d);
        std::printf("single-shot : decoded=%zu crc_failures=%llu protocol_error=%d\n",
                    got, static_cast<unsigned long long>(d.crc_failures()), d.protocol_error());
    }

    {
        const auto t0 = std::chrono::steady_clock::now();
        framing::Decoder d;
        std::size_t got = 0;
        for (uint8_t b : stream) {
            d.feed(&b, 1);
            got += drain(d);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t1 - t0).count();
        const double mbps = static_cast<double>(stream.size()) / sec / (1024.0 * 1024.0);
        std::printf("one-byte    : decoded=%zu crc_failures=%llu throughput=%.2f MB/s\n",
                    got, static_cast<unsigned long long>(d.crc_failures()), mbps);
    }

    {
        framing::Decoder d;
        std::size_t got = 0;
        std::size_t pos = 0;
        uint32_t chunk_seed = 7;
        while (pos < stream.size()) {
            chunk_seed = chunk_seed * 1103515245u + 12345u;
            const std::size_t n = 1 + (chunk_seed % 97);
            const std::size_t take = std::min(n, stream.size() - pos);
            d.feed(stream.data() + pos, take);
            got += drain(d);
            pos += take;
        }
        std::printf("random-chunks: decoded=%zu crc_failures=%llu\n",
                    got, static_cast<unsigned long long>(d.crc_failures()));
    }

    tcp_case(stream, true, "1-byte");
    tcp_case(stream, false, "merged");

    {
        std::vector<uint8_t> four;
        for (int i = 0; i < 4; ++i) {
            auto payload = make_payload(100, 100 + i);
            auto frame = framing::encode(1, payload.data(), payload.size());
            four.insert(four.end(), frame.begin(), frame.end());
        }
        const std::size_t first_three = framing::kHeaderSize + 100;
        framing::Decoder d;
        d.feed(four.data(), first_three * 3 + 50);
        const std::size_t before = drain(d);
        const std::size_t buffered = d.buffered();
        d.feed(four.data() + first_three * 3 + 50, four.size() - (first_three * 3 + 50));
        const std::size_t after = drain(d);
        std::printf("partial     : first=%zu buffered_after_first=%zu then=%zu total=%zu\n",
                    before, buffered, after, before + after);
    }

    {
        std::vector<uint8_t> two;
        for (int i = 0; i < 2; ++i) {
            auto payload = make_payload(32, 9 + i);
            auto frame = framing::encode(1, payload.data(), payload.size());
            two.insert(two.end(), frame.begin(), frame.end());
        }
        two[framing::kHeaderSize + 1] ^= 0xFF;
        framing::Decoder d;
        d.feed(two.data(), two.size());
        const std::size_t got = drain(d);
        std::printf("corrupt     : decoded=%zu crc_failures=%llu\n",
                    got, static_cast<unsigned long long>(d.crc_failures()));
    }
    return 0;
}
