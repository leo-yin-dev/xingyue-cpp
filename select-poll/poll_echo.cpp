// poll_echo.cpp — poll-based echo server without the FD_SETSIZE ceiling.
// build: g++ -std=c++17 -O2 -Wall -Wextra poll_echo.cpp -o poll_echo
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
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
    int port = 9509;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (argv[i][0] != '-') {
            port = std::atoi(argv[i]);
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

    sockaddr_in bound{};
    socklen_t blen = sizeof(bound);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&bound), &blen);
    std::printf("READY port=%d\n", ntohs(bound.sin_port));
    std::fflush(stdout);

    std::vector<pollfd> pfds;
    pfds.push_back(pollfd{lfd, POLLIN, 0});
    char buf[65536];

    while (!g_stop) {
        const int rc = ::poll(pfds.data(), pfds.size(), 1000);
        if (rc < 0) {
            if (errno == EINTR) continue;
            std::perror("poll");
            break;
        }
        if (rc == 0) continue;

        if ((pfds[0].revents & POLLIN) != 0) {
            for (;;) {
                const int c = ::accept(lfd, nullptr, nullptr);
                if (c < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
                pfds.push_back(pollfd{c, POLLIN, 0});
                ++g_accepted;
                if (pfds.size() == 2 || pfds.size() % 100 == 0) {
                    std::printf("ACCEPT total=%zu fd=%d\n", pfds.size() - 1, c);
                    std::fflush(stdout);
                }
            }
        }

        for (std::size_t i = 1; i < pfds.size();) {
            if ((pfds[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
                ++i;
                continue;
            }
            const int fd = pfds[i].fd;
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
            pfds.erase(pfds.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    for (std::size_t i = 1; i < pfds.size(); ++i) ::close(pfds[i].fd);
    ::close(lfd);
    std::printf("STATS accepted=%llu active=0\n", g_accepted);
    return 0;
}
