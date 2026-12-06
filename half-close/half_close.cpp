// half_close.cpp — shutdown(SHUT_WR) vs close, and why close with unread data sends RST.
// build: g++ -std=c++17 -O2 -Wall -Wextra half_close.cpp -o half_close
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace {

int make_listener(uint16_t& port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return -1;
    if (::listen(fd, 8) != 0) return -1;
    socklen_t len = sizeof(addr);
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
    port = ntohs(addr.sin_port);
    return fd;
}

int connect_to(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("connect");
        ::close(fd);
        return -1;
    }
    return fd;
}

void scenario_half_close() {
    std::printf("\n== shutdown(SHUT_WR) ==\n");
    uint16_t port = 0;
    int lfd = make_listener(port);
    std::fflush(stdout);
    pid_t pid = ::fork();
    if (pid == 0) {
        ::close(lfd);
        int fd = connect_to(port);
        ::usleep(200 * 1000);
        char buf[64];
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        std::printf("client recv after server FIN: n=%zd (%s)\n", n,
                    n == 0 ? "EOF, read side closed" : "unexpected");
        const char msg[] = "data-after-fin";
        n = ::send(fd, msg, sizeof(msg) - 1, MSG_NOSIGNAL);
        std::printf("client send after seeing FIN: n=%zd\n", n);
        ::usleep(200 * 1000);
        ::close(fd);
        std::fflush(stdout);
        _exit(0);
    }
    int c = ::accept(lfd, nullptr, nullptr);
    if (::shutdown(c, SHUT_WR) != 0) std::perror("shutdown");
    std::printf("server called shutdown(SHUT_WR), read side still open\n");
    ::usleep(500 * 1000);
    char buf[64];
    ssize_t n = ::recv(c, buf, sizeof(buf), 0);
    std::printf("server recv after FIN: n=%zd data=\"%.*s\"\n",
                n, n > 0 ? static_cast<int>(n) : 0, buf);
    n = ::recv(c, buf, sizeof(buf), 0);
    std::printf("server recv after peer close: n=%zd errno=%d (%s)\n",
                n, errno, n < 0 ? std::strerror(errno) : "none");
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

void scenario_close_rst() {
    std::printf("\n== close() with unread data ==\n");
    uint16_t port = 0;
    int lfd = make_listener(port);
    std::fflush(stdout);
    pid_t pid = ::fork();
    if (pid == 0) {
        ::close(lfd);
        int fd = connect_to(port);
        char payload[4096];
        std::memset(payload, 'A', sizeof(payload));
        ssize_t n = ::send(fd, payload, sizeof(payload), MSG_NOSIGNAL);
        std::printf("client sent: n=%zd\n", n);
        ::usleep(500 * 1000);
        char buf[16];
        n = ::recv(fd, buf, sizeof(buf), 0);
        std::printf("client recv after server close: n=%zd errno=%d (%s)\n",
                    n, errno, n < 0 ? std::strerror(errno) : "none");
        ::close(fd);
        std::fflush(stdout);
        _exit(0);
    }
    int c = ::accept(lfd, nullptr, nullptr);
    int pending = 0;
    for (int i = 0; i < 200; ++i) {
        if (::ioctl(c, FIONREAD, &pending) == 0 && pending >= 4096) break;
        ::usleep(10 * 1000);
    }
    std::printf("server closes with %d unread bytes in receive queue\n", pending);
    ::close(c);  // unread data => RST instead of FIN
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

}  // namespace

int main() {
    scenario_half_close();
    scenario_close_rst();
    return 0;
}
