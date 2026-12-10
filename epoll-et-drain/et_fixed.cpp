// et_fixed.cpp — ET done right: nonblocking fd + recv loop until EAGAIN.
// build: g++ -std=c++17 -O2 -Wall -Wextra -Werror et_fixed.cpp -o et_fixed
// usage: ./et_fixed [--port N]
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

volatile sig_atomic_t g_stop = 0;

void on_signal(int) { g_stop = 1; }

int set_nonblock(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int make_listener(int port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    set_nonblock(fd);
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
    if (::listen(fd, 128) != 0) {
        std::perror("listen");
        ::close(fd);
        return -1;
    }
    return fd;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 9702;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        }
    }

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);

    const int lfd = make_listener(port);
    if (lfd < 0) return 1;
    const int epfd = ::epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) {
        std::perror("epoll_create1");
        return 1;
    }

    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = lfd;
    if (::epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev) != 0) {
        std::perror("epoll_ctl listen");
        return 1;
    }

    std::printf("READY mode=ET-drain port=%d\n", port);
    std::fflush(stdout);

    epoll_event events[64];
    unsigned long accepted = 0;
    unsigned long reads = 0;
    unsigned long bytes_out = 0;
    char buf[65536];

    while (!g_stop) {
        const int nready = ::epoll_wait(epfd, events, 64, 1000);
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
                    if (c < 0) break;
                    epoll_event cev{};
                    cev.events = static_cast<uint32_t>(EPOLLIN) |
                                 static_cast<uint32_t>(EPOLLET);
                    cev.data.fd = c;
                    if (::epoll_ctl(epfd, EPOLL_CTL_ADD, c, &cev) != 0) {
                        ::close(c);
                        continue;
                    }
                    ++accepted;
                    std::printf("ACCEPT fd=%d total=%lu\n", c, accepted);
                    std::fflush(stdout);
                }
                continue;
            }
            if ((events[i].events & (EPOLLERR | EPOLLHUP)) != 0) {
                ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                ::close(fd);
                continue;
            }

            // FIX: drain until EAGAIN; ET only reports state changes, so a
            // single event must consume everything currently buffered.
            for (;;) {
                const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
                if (n > 0) {
                    ++reads;
                    std::printf("READ fd=%d n=%zd\n", fd, n);
                    std::fflush(stdout);
                    std::size_t off = 0;
                    bool sent_ok = true;
                    while (off < static_cast<std::size_t>(n)) {
                        const ssize_t s = ::send(fd, buf + off,
                                                 static_cast<std::size_t>(n) - off,
                                                 MSG_NOSIGNAL);
                        if (s <= 0) {
                            sent_ok = false;
                            break;
                        }
                        off += static_cast<std::size_t>(s);
                    }
                    bytes_out += off;
                    if (!sent_ok) {
                        ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                        ::close(fd);
                        break;
                    }
                    continue;
                }
                if (n == 0) {
                    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                    ::close(fd);
                    break;
                }
                if (errno == EINTR) continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                ::close(fd);
                break;
            }
        }
    }

    std::printf("STATS accepted=%lu reads=%lu bytes_out=%lu\n",
                accepted, reads, bytes_out);
    ::close(epfd);
    ::close(lfd);
    return 0;
}
