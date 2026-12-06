// slow_client.cpp — slow-reader demo and poll-based echo benchmark.
// build: g++ -std=c++17 -O2 -Wall -Wextra slow_client.cpp -o slow_client
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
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
        ::close(fd);
        return -1;
    }
    return fd;
}

bool set_nonblocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

std::size_t send_nonblocking(int fd, const char* data, std::size_t len, int timeout_ms) {
    std::size_t off = 0;
    const double deadline = now_ms() + timeout_ms;
    while (off < len) {
        const ssize_t n = ::send(fd, data + off, len - off, MSG_NOSIGNAL);
        if (n > 0) {
            off += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            const double left = deadline - now_ms();
            if (left <= 0) break;
            pollfd p{fd, POLLOUT, 0};
            ::poll(&p, 1, static_cast<int>(left));
            continue;
        }
        break;
    }
    return off;
}

std::size_t recv_until(int fd, std::size_t want, int timeout_ms) {
    std::size_t got = 0;
    const double deadline = now_ms() + timeout_ms;
    char buf[65536];
    while (got < want) {
        const double left = deadline - now_ms();
        if (left <= 0) break;
        pollfd p{fd, POLLIN, 0};
        const int rc = ::poll(&p, 1, static_cast<int>(left));
        if (rc <= 0) continue;
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n > 0) {
            got += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
        break;
    }
    return got;
}

void slow_reader(int port, std::size_t bytes, int sleep_ms) {
    const int fd = connect_to(port);
    if (fd < 0) {
        std::perror("slow: connect");
        return;
    }
    set_nonblocking(fd);
    std::vector<char> data(bytes, 'A');
    const double t0 = now_ms();
    const std::size_t sent = send_nonblocking(fd, data.data(), data.size(), 5000);
    std::printf("A sent %zu/%zu bytes in %.0f ms, then stops reading\n",
                sent, bytes, now_ms() - t0);
    std::fflush(stdout);

    ::usleep(static_cast<useconds_t>(sleep_ms) * 1000);
    const double drained_at = now_ms();
    const std::size_t got = recv_until(fd, sent, 15000);
    std::printf("A drained %zu/%zu bytes after %.0f ms sleep (t=%.0f ms)\n",
                got, sent, drained_at - t0, now_ms() - t0);
    std::fflush(stdout);
    ::close(fd);
}

void slow_demo(int port, std::size_t bytes, int sleep_ms) {
    std::thread a(slow_reader, port, bytes, sleep_ms);
    ::usleep(500 * 1000);

    const int b = connect_to(port);
    if (b < 0) {
        std::perror("B connect");
        a.join();
        return;
    }
    const char ping[] = "ping";
    ::send(b, ping, sizeof(ping) - 1, MSG_NOSIGNAL);
    const double t0 = now_ms();
    char buf[32];
    pollfd p{b, POLLIN, 0};
    const int rc = ::poll(&p, 1, 10000);
    if (rc > 0) {
        const ssize_t n = ::recv(b, buf, sizeof(buf), 0);
        std::printf("B ping echoed after %.0f ms (n=%zd)\n", now_ms() - t0, n);
    } else {
        std::printf("B ping not echoed within 10 s\n");
    }
    std::fflush(stdout);
    ::close(b);
    a.join();
}

struct Conn {
    int fd = -1;
    std::size_t sent = 0;
    std::size_t received = 0;
};

void bench(int port, int conns, int seconds, int size) {
    std::vector<Conn> c(static_cast<std::size_t>(conns));
    std::vector<char> request(static_cast<std::size_t>(size), 'x');
    std::vector<char> scratch(65536);
    int connected = 0;

    for (auto& x : c) {
        x.fd = connect_to(port);
        if (x.fd >= 0) {
            set_nonblocking(x.fd);
            ++connected;
        }
    }
    std::printf("BENCH connected=%d/%d size=%d seconds=%d\n", connected, conns, size, seconds);
    std::fflush(stdout);
    if (connected == 0) return;

    std::vector<pollfd> pfds(static_cast<std::size_t>(conns));
    unsigned long long completed = 0;
    unsigned long long errors = 0;
    const double start = now_ms();
    const double deadline = start + static_cast<double>(seconds) * 1000.0;

    while (now_ms() < deadline) {
        for (int i = 0; i < conns; ++i) {
            pfds[static_cast<std::size_t>(i)] =
                pollfd{c[i].fd, static_cast<short>(c[i].sent < static_cast<std::size_t>(size)
                                                    ? POLLOUT
                                                    : POLLIN), 0};
        }
        const double left = deadline - now_ms();
        const int timeout_ms = left <= 0 ? 0 : (left > 100 ? 100 : static_cast<int>(left));
        const int rc = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), timeout_ms);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < conns; ++i) {
            if (pfds[static_cast<std::size_t>(i)].revents == 0) continue;
            Conn& x = c[static_cast<std::size_t>(i)];
            if (x.fd < 0) continue;
            if (pfds[static_cast<std::size_t>(i)].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                ++errors;
                ::close(x.fd);
                x.fd = -1;
                continue;
            }
            if (x.sent < static_cast<std::size_t>(size)) {
                const ssize_t n = ::send(x.fd, request.data() + x.sent,
                                         request.size() - x.sent, MSG_NOSIGNAL);
                if (n > 0) {
                    x.sent += static_cast<std::size_t>(n);
                } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                    continue;
                } else {
                    ++errors;
                    ::close(x.fd);
                    x.fd = -1;
                }
                continue;
            }
            const ssize_t n = ::recv(x.fd, scratch.data(), scratch.size(), 0);
            if (n > 0) {
                x.received += static_cast<std::size_t>(n);
                if (x.received == static_cast<std::size_t>(size)) {
                    ++completed;
                    x.sent = 0;
                    x.received = 0;
                }
            } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                continue;
            } else {
                ++errors;
                ::close(x.fd);
                x.fd = -1;
            }
        }
    }

    const double elapsed = (now_ms() - start) / 1000.0;
    for (auto& x : c) {
        if (x.fd >= 0) ::close(x.fd);
    }
    std::printf("BENCH conns=%d seconds=%.2f completed=%llu errors=%llu qps=%.0f\n",
                conns, elapsed, completed, errors, completed / elapsed);
    std::fflush(stdout);
}

void usage(const char* prog) {
    std::printf("usage: %s slow --port N [--bytes N] [--sleep-ms N]\n", prog);
    std::printf("       %s bench --port N [--conns N] [--seconds N] [--size N]\n", prog);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }
    const bool slow = std::strcmp(argv[1], "slow") == 0;
    const bool bench_mode = std::strcmp(argv[1], "bench") == 0;
    if (!slow && !bench_mode) {
        usage(argv[0]);
        return 2;
    }

    int port = 9100;
    int conns = 10;
    int seconds = 3;
    int size = 64;
    std::size_t bytes = 256 * 1024;
    int sleep_ms = 3000;

    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--conns") == 0 && i + 1 < argc) {
            conns = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            seconds = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            size = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--bytes") == 0 && i + 1 < argc) {
            bytes = static_cast<std::size_t>(std::strtoull(argv[++i], nullptr, 10));
        } else if (std::strcmp(argv[i], "--sleep-ms") == 0 && i + 1 < argc) {
            sleep_ms = std::atoi(argv[++i]);
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (port <= 0 || conns <= 0 || seconds <= 0 || size <= 0 || bytes == 0 || sleep_ms < 0) {
        usage(argv[0]);
        return 2;
    }

    if (slow) {
        slow_demo(port, bytes, sleep_ms);
    } else {
        bench(port, conns, seconds, size);
    }
    return 0;
}
