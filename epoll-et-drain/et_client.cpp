// et_client.cpp — send N bytes, then collect the echo with an idle timeout.
// build: g++ -std=c++17 -O2 -Wall -Wextra -Werror et_client.cpp -o et_client
// usage: ./et_client [--port N] [--bytes N] [--wait-ms N]
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

double now_ms() {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(tp).count();
}

int connect_to(int port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("connect");
        ::close(fd);
        return -1;
    }
    return fd;
}

int set_nonblock(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

bool send_all(int fd, std::size_t bytes) {
    std::vector<char> buf(65536, 'x');
    std::size_t off = 0;
    while (off < bytes) {
        const std::size_t chunk = std::min(buf.size(), bytes - off);
        const ssize_t n = ::send(fd, buf.data(), chunk, MSG_NOSIGNAL);
        if (n > 0) {
            off += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            pollfd p{fd, POLLOUT, 0};
            if (::poll(&p, 1, 1000) <= 0) return false;
            continue;
        }
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 9701;
    std::size_t bytes = 1024 * 1024;
    int wait_ms = 2000;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--bytes") == 0 && i + 1 < argc) {
            bytes = static_cast<std::size_t>(std::strtoull(argv[++i], nullptr, 10));
        } else if (std::strcmp(argv[i], "--wait-ms") == 0 && i + 1 < argc) {
            wait_ms = std::atoi(argv[++i]);
        }
    }

    const int fd = connect_to(port);
    if (fd < 0) return 1;
    set_nonblock(fd);

    const double t0 = now_ms();
    if (!send_all(fd, bytes)) {
        std::printf("CLIENT sent=0 echoed=0 status=send-failed\n");
        ::close(fd);
        return 1;
    }

    std::vector<char> rbuf(65536);
    std::size_t got = 0;
    unsigned long reads = 0;
    bool stalled = false;
    while (got < bytes) {
        pollfd p{fd, POLLIN, 0};
        const int rc = ::poll(&p, 1, wait_ms);
        if (rc == 0) {
            stalled = true;
            break;
        }
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        const ssize_t n = ::recv(fd, rbuf.data(), rbuf.size(), 0);
        if (n > 0) {
            got += static_cast<std::size_t>(n);
            ++reads;
            continue;
        }
        if (n == 0) break;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
        break;
    }
    const double elapsed = now_ms() - t0;

    std::printf("CLIENT sent=%zu echoed=%zu reads=%lu elapsed_ms=%.1f status=%s\n",
                bytes, got, reads, elapsed,
                stalled ? "stalled" : (got == bytes ? "complete" : "short"));
    ::close(fd);
    return stalled ? 2 : 0;
}
