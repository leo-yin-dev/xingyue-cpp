// select_echo.cpp — select-based echo server, bounded by FD_SETSIZE.
// build: g++ -std=c++17 -O2 -Wall -Wextra select_echo.cpp -o select_echo
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

volatile sig_atomic_t g_stop = 0;
unsigned long long g_accepted = 0;

void on_signal(int) { g_stop = 1; }

int make_listener(int port) {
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
    if (::listen(fd, 512) != 0) {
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

}  // namespace

int main(int argc, char** argv) {
    int port = 9508;
    if (argc > 1) port = std::atoi(argv[1]);

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);

    const int lfd = make_listener(port);
    if (lfd < 0) return 1;

    sockaddr_in bound{};
    socklen_t blen = sizeof(bound);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&bound), &blen);
    std::printf("READY port=%d FD_SETSIZE=%d\n", ntohs(bound.sin_port), FD_SETSIZE);
    std::fflush(stdout);

    std::vector<int> clients;
    char buf[65536];

    while (!g_stop) {
        int maxfd = lfd;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(lfd, &rfds);
        for (int fd : clients) {
            FD_SET(fd, &rfds);
            if (fd > maxfd) maxfd = fd;
        }

        timeval tv{1, 0};
        const int rc = ::select(maxfd + 1, &rfds, nullptr, nullptr, &tv);
        if (rc < 0) {
            if (errno == EINTR) continue;
            std::perror("select");
            break;
        }
        if (rc == 0) continue;

        if (FD_ISSET(lfd, &rfds)) {
            for (;;) {
                const int c = ::accept(lfd, nullptr, nullptr);
                if (c < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
                if (c >= FD_SETSIZE) {
                    std::printf("REJECT fd=%d >= FD_SETSIZE\n", c);
                    ::close(c);
                    continue;
                }
                clients.push_back(c);
                ++g_accepted;
                if (clients.size() == 1 || clients.size() % 100 == 0) {
                    std::printf("ACCEPT total=%zu fd=%d\n", clients.size(), c);
                    std::fflush(stdout);
                }
            }
        }

        for (std::size_t i = 0; i < clients.size();) {
            const int fd = clients[i];
            if (!FD_ISSET(fd, &rfds)) {
                ++i;
                continue;
            }
            const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
            if (n > 0) {
                if (send_all(fd, buf, static_cast<std::size_t>(n))) {
                    ++i;
                    continue;
                }
            } else if (n < 0 && errno == EINTR) {
                ++i;
                continue;
            }
            ::close(fd);
            clients.erase(clients.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    for (int fd : clients) ::close(fd);
    ::close(lfd);
    std::printf("STATS accepted=%llu active=0 max_clients=%d\n", g_accepted, FD_SETSIZE - 1);
    return 0;
}
