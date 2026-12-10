// epoll_echo.cpp — epoll echo server, LT by default, ET with --et.
// build: g++ -std=c++17 -O2 -Wall -Wextra epoll_echo.cpp -o epoll_echo
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

volatile sig_atomic_t g_stop = 0;
unsigned long long g_accepted = 0;
unsigned long long g_requests = 0;
unsigned long long g_bytes = 0;

void on_signal(int) { g_stop = 1; }

int make_listener(int port, int backlog) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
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
    if (::listen(fd, backlog) != 0) {
        std::perror("listen");
        ::close(fd);
        return -1;
    }
    return fd;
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

void close_client(int epfd, int fd) {
    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
    ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    int port = 9609;
    int backlog = 8192;
    bool et = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--backlog") == 0 && i + 1 < argc) {
            backlog = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--et") == 0) {
            et = true;
        }
    }

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);

    const int lfd = make_listener(port, backlog);
    if (lfd < 0) return 1;
    const int epfd = ::epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) {
        std::perror("epoll_create1");
        return 1;
    }

    epoll_event ev{};
    ev.events = static_cast<uint32_t>(EPOLLIN) |
                (et ? static_cast<uint32_t>(EPOLLET) : 0u);
    ev.data.fd = lfd;
    if (::epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev) != 0) {
        std::perror("epoll_ctl listen");
        return 1;
    }

    sockaddr_in bound{};
    socklen_t blen = sizeof(bound);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&bound), &blen);
    std::printf("READY port=%d mode=%s backlog=%d\n", ntohs(bound.sin_port),
                et ? "ET" : "LT", backlog);
    std::fflush(stdout);

    epoll_event events[256];
    char buf[65536];

    while (!g_stop) {
        const int nready = ::epoll_wait(epfd, events, 256, 1000);
        if (nready < 0) {
            if (errno == EINTR) continue;
            std::perror("epoll_wait");
            break;
        }
        for (int i = 0; i < nready; ++i) {
            const int fd = events[i].data.fd;
            if (fd == lfd) {
                for (;;) {
                    const int c = ::accept4(lfd, nullptr, nullptr,
                                            SOCK_NONBLOCK | SOCK_CLOEXEC);
                    if (c < 0) {
                        if (errno == EINTR) continue;
                        break;
                    }
                    epoll_event cev{};
                    cev.events = static_cast<uint32_t>(EPOLLIN) |
                                 (et ? static_cast<uint32_t>(EPOLLET) : 0u);
                    cev.data.fd = c;
                    if (::epoll_ctl(epfd, EPOLL_CTL_ADD, c, &cev) != 0) {
                        ::close(c);
                        continue;
                    }
                    ++g_accepted;
                    if (g_accepted == 1 || g_accepted % 1000 == 0) {
                        std::printf("ACCEPT total=%llu fd=%d\n", g_accepted, c);
                        std::fflush(stdout);
                    }
                }
                continue;
            }

            if ((events[i].events & (EPOLLERR | EPOLLHUP)) != 0) {
                close_client(epfd, fd);
                continue;
            }

            for (;;) {
                const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
                if (n > 0) {
                    ++g_requests;
                    g_bytes += static_cast<unsigned long long>(n);
                    if (!send_all(fd, buf, static_cast<std::size_t>(n))) {
                        close_client(epfd, fd);
                        break;
                    }
                    continue;
                }
                if (n == 0) {
                    close_client(epfd, fd);
                    break;
                }
                if (errno == EINTR) continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                close_client(epfd, fd);
                break;
            }
        }
    }

    rusage ru{};
    ::getrusage(RUSAGE_SELF, &ru);
    std::printf("STATS accepted=%llu requests=%llu bytes=%llu "
                "cpu_user_s=%.3f cpu_sys_s=%.3f rss_kb=%ld\n",
                g_accepted, g_requests, g_bytes,
                static_cast<double>(ru.ru_utime.tv_sec) + ru.ru_utime.tv_usec / 1e6,
                static_cast<double>(ru.ru_stime.tv_sec) + ru.ru_stime.tv_usec / 1e6,
                ru.ru_maxrss);
    ::close(epfd);
    ::close(lfd);
    return 0;
}
