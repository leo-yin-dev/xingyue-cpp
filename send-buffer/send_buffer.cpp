// send_buffer.cpp — send() succeeds when bytes enter the kernel buffer.
// build: g++ -std=c++17 -O2 -Wall -Wextra send_buffer.cpp -o send_buffer
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

double now_ms() {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(tp).count();
}

int connect_to(uint16_t port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

int queued_bytes(int fd) {
    int outq = 0;
    if (::ioctl(fd, TIOCOUTQ, &outq) != 0) return -1;
    return outq;
}

void client(uint16_t port) {
    const int fd = connect_to(port);
    if (fd < 0) {
        std::perror("client connect");
        _exit(1);
    }
    std::printf("client: connected, not reading for 2000 ms\n");
    std::fflush(stdout);
    ::usleep(2000 * 1000);

    char buf[65536];
    std::size_t total = 0;
    const double t0 = now_ms();
    for (;;) {
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n > 0) {
            total += static_cast<std::size_t>(n);
            ::usleep(30 * 1000);  // slow reader: 64 KB every 30 ms
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        break;
    }
    std::printf("client: received %zu bytes in %.0f ms\n", total, now_ms() - t0);
    std::fflush(stdout);
    ::close(fd);
    _exit(0);
}

void server(int lfd, pid_t child) {
    const int fd = ::accept(lfd, nullptr, nullptr);
    if (fd < 0) {
        std::perror("accept");
        _exit(1);
    }
    int sndbuf = 4096;
    ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
    socklen_t slen = sizeof(sndbuf);
    ::getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, &slen);
    std::printf("server: SO_SNDBUF requested=4096 actual=%d\n", sndbuf);

    constexpr std::size_t kChunk = 4096;
    constexpr std::size_t kTotal = 1024 * 1024;
    char chunk[kChunk];
    std::memset(chunk, 'x', sizeof(chunk));

    std::size_t total = 0;
    int blocked = 0;
    const double t0 = now_ms();
    while (total < kTotal) {
        const int before = queued_bytes(fd);
        const double s0 = now_ms();
        ssize_t n = ::send(fd, chunk, kChunk, MSG_NOSIGNAL);
        while (n < 0 && errno == EINTR) {
            n = ::send(fd, chunk, kChunk, MSG_NOSIGNAL);
        }
        const double cost = now_ms() - s0;
        if (n <= 0) {
            std::printf("server: send failed after %zu bytes: %s\n", total, std::strerror(errno));
            break;
        }
        total += static_cast<std::size_t>(n);
        const int after = queued_bytes(fd);
        const std::size_t index = total / kChunk;
        if (index <= 8 || cost >= 100.0) {
            std::printf("server: send #%zu n=%zd queued=%d->%d cost=%.1f ms total=%zu\n",
                        index, n, before, after, cost, total);
            std::fflush(stdout);
        }
        if (cost >= 100.0 && blocked < 3) {
            std::printf("server: send blocked for %.0f ms (slow client not reading)\n", cost);
            std::fflush(stdout);
            ++blocked;
        }
    }
    const double elapsed = now_ms() - t0;
    std::printf("server: queued_final=%d total=%zu elapsed=%.0f ms\n",
                queued_bytes(fd), total, elapsed);
    ::shutdown(fd, SHUT_WR);
    ::close(fd);
    ::close(lfd);
    int status = 0;
    ::waitpid(child, &status, 0);
}

}  // namespace

int main() {
    const int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind");
        return 1;
    }
    ::listen(lfd, 4);
    socklen_t len = sizeof(addr);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &len);
    const uint16_t port = ntohs(addr.sin_port);

    std::fflush(stdout);
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::close(lfd);
        client(port);
    }
    server(lfd, pid);
    return 0;
}
