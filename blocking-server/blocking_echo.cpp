// blocking_echo.cpp — single-thread vs thread-per-connection blocking echo.
// build: g++ -std=c++17 -O2 -Wall -Wextra blocking_echo.cpp -o blocking_echo
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {

volatile sig_atomic_t g_stop = 0;

void on_signal(int) { g_stop = 1; }

struct Stats {
    std::atomic<unsigned long long> accepted{0};
    std::atomic<unsigned long long> requests{0};
    std::atomic<unsigned long long> active{0};
    std::atomic<unsigned long long> peak_active{0};
};

Stats g_stats;
int g_sndbuf = 0;
std::chrono::steady_clock::time_point g_start;

unsigned long long read_status(const char* key) {
    FILE* f = std::fopen("/proc/self/status", "r");
    if (f == nullptr) return 0;
    char line[256];
    const std::size_t klen = std::strlen(key);
    unsigned long long value = 0;
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        if (std::strncmp(line, key, klen) == 0) {
            std::sscanf(line + klen, "%llu", &value);
            break;
        }
    }
    std::fclose(f);
    return value;
}

void set_sndbuf(int fd, int bytes) {
    if (bytes <= 0) return;
    if (::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &bytes, sizeof(bytes)) != 0) {
        std::perror("setsockopt(SO_SNDBUF)");
    }
}

bool send_all(int fd, const char* data, std::size_t len) {
    std::size_t off = 0;
    while (off < len) {
        const ssize_t n = ::send(fd, data + off, len - off, MSG_NOSIGNAL);
        if (n > 0) {
            off += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        return false;
    }
    return true;
}

void handle_client(int fd) {
    set_sndbuf(fd, g_sndbuf);
    char buf[65536];
    for (;;) {
        if (g_stop) break;
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n > 0) {
            g_stats.requests.fetch_add(1);
            if (!send_all(fd, buf, static_cast<std::size_t>(n))) break;
            continue;
        }
        if (n == 0) break;
        if (errno == EINTR) continue;
        break;
    }
    g_stats.active.fetch_sub(1);
    ::close(fd);
}

void print_stats(double elapsed_s) {
    const unsigned long long requests = g_stats.requests.load();
    const double qps = elapsed_s > 0 ? static_cast<double>(requests) / elapsed_s : 0.0;
    rusage ru{};
    ::getrusage(RUSAGE_SELF, &ru);
    std::printf("STATS accepted=%llu requests=%llu qps=%.0f active=%llu "
                "peak_active=%llu threads=%llu rss_kb=%llu vm_kb=%llu "
                "voluntary_ctxt=%ld nonvoluntary_ctxt=%ld elapsed_s=%.2f\n",
                g_stats.accepted.load(), requests, qps, g_stats.active.load(),
                g_stats.peak_active.load(), read_status("Threads:"),
                read_status("VmRSS:"), read_status("VmSize:"),
                ru.ru_nvcsw, ru.ru_nivcsw, elapsed_s);
    std::fflush(stdout);
}

int make_listener(int port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind");
        ::close(fd);
        return -1;
    }
    if (::listen(fd, 4096) != 0) {
        std::perror("listen");
        ::close(fd);
        return -1;
    }
    return fd;
}

void usage(const char* prog) {
    std::printf("usage: %s [--port N] [--mode single|thread] [--sndbuf N]\n", prog);
}

}  // namespace

int main(int argc, char** argv) {
    int port = 9100;
    int sndbuf = 0;
    bool thread_mode = true;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--sndbuf") == 0 && i + 1 < argc) {
            sndbuf = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            const char* mode = argv[++i];
            if (std::strcmp(mode, "single") == 0) {
                thread_mode = false;
            } else if (std::strcmp(mode, "thread") == 0) {
                thread_mode = true;
            } else {
                usage(argv[0]);
                return 2;
            }
        } else if (std::strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);

    const int lfd = make_listener(port);
    if (lfd < 0) return 1;

    sockaddr_in bound{};
    socklen_t blen = sizeof(bound);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&bound), &blen);
    port = ntohs(bound.sin_port);
    g_sndbuf = sndbuf;
    g_start = std::chrono::steady_clock::now();

    std::printf("READY mode=%s port=%d sndbuf=%d\n",
                thread_mode ? "thread" : "single", port, sndbuf);
    std::fflush(stdout);

    while (!g_stop) {
        pollfd p{lfd, POLLIN, 0};
        const int rc = ::poll(&p, 1, 200);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (rc == 0) continue;

        const int c = ::accept(lfd, nullptr, nullptr);
        if (c < 0) {
            if (errno == EINTR) continue;
            break;
        }
        g_stats.accepted.fetch_add(1);
        const unsigned long long active_now = g_stats.active.fetch_add(1) + 1;
        unsigned long long peak = g_stats.peak_active.load();
        while (active_now > peak &&
               !g_stats.peak_active.compare_exchange_weak(peak, active_now)) {
        }

        if (thread_mode) {
            std::thread(handle_client, c).detach();
        } else {
            handle_client(c);
        }
    }

    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    ::close(lfd);
    print_stats(elapsed);
    return 0;
}
