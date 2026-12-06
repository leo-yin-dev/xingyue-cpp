// recv_cases.cpp — four recv return values on real TCP sockets.
// build: g++ -std=c++17 -O2 -Wall -Wextra recv_cases.cpp -o recv_cases
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {

volatile sig_atomic_t g_alarm = 0;

void on_alarm(int) { g_alarm = 1; }

int make_listener(uint16_t& port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return -1;
    if (::listen(fd, 4) != 0) return -1;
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
        ::close(fd);
        return -1;
    }
    return fd;
}

double now_ms() {
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) / 1e6;
}

void child_connect(uint16_t port, int action) {
    int fd = connect_to(port);
    if (fd < 0) _exit(1);
    if (action == 1) {
        const char msg[] = "hello";
        ssize_t n = ::send(fd, msg, sizeof(msg) - 1, MSG_NOSIGNAL);
        (void)n;
    } else if (action == 2) {
        ::shutdown(fd, SHUT_WR);
    }
    ::usleep(action == 3 ? 2000 * 1000 : 300 * 1000);
    ::close(fd);
    std::fflush(stdout);
    _exit(0);
}

int spawn_client(uint16_t port, int action) {
    std::fflush(stdout);
    pid_t pid = ::fork();
    if (pid == 0) child_connect(port, action);
    return pid;
}

void case_positive() {
    uint16_t port = 0;
    int lfd = make_listener(port);
    pid_t pid = spawn_client(port, 1);
    int c = ::accept(lfd, nullptr, nullptr);
    char buf[64];
    errno = 0;
    ssize_t n = ::recv(c, buf, sizeof(buf), 0);
    std::printf("recv > 0 : n=%zd data=\"%.*s\" errno=%d\n",
                n, n > 0 ? static_cast<int>(n) : 0, buf, errno);
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

void case_fin() {
    uint16_t port = 0;
    int lfd = make_listener(port);
    pid_t pid = spawn_client(port, 2);
    int c = ::accept(lfd, nullptr, nullptr);
    char buf[64];
    errno = 0;
    ssize_t n = ::recv(c, buf, sizeof(buf), 0);
    std::printf("recv == 0: n=%zd errno=%d (%s)\n",
                n, errno, n == 0 ? "peer sent FIN" : std::strerror(errno));
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

void case_eagain() {
    uint16_t port = 0;
    int lfd = make_listener(port);
    pid_t pid = spawn_client(port, 3);
    int c = ::accept(lfd, nullptr, nullptr);
    int flags = ::fcntl(c, F_GETFL, 0);
    ::fcntl(c, F_SETFL, flags | O_NONBLOCK);
    char buf[64];
    errno = 0;
    ssize_t n = ::recv(c, buf, sizeof(buf), 0);
    std::printf("recv EAGAIN: n=%zd errno=%d (%s)\n", n, errno, std::strerror(errno));
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

void case_eintr() {
    uint16_t port = 0;
    int lfd = make_listener(port);
    pid_t pid = spawn_client(port, 3);
    int c = ::accept(lfd, nullptr, nullptr);

    struct sigaction sa{};
    sa.sa_handler = on_alarm;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;  // no SA_RESTART: recv must return EINTR
    ::sigaction(SIGALRM, &sa, nullptr);

    char buf[64];
    const double t0 = now_ms();
    ::alarm(1);
    errno = 0;
    ssize_t n = ::recv(c, buf, sizeof(buf), 0);
    const int saved = errno;
    ::alarm(0);
    const double elapsed = now_ms() - t0;
    std::printf("recv EINTR: n=%zd errno=%d (%s) elapsed=%.0fms alarm=%d\n",
                n, saved, std::strerror(saved), elapsed, static_cast<int>(g_alarm));
    ::close(c);
    ::close(lfd);
    ::waitpid(pid, nullptr, 0);
}

}  // namespace

int main() {
    case_positive();
    case_fin();
    case_eagain();
    case_eintr();
    return 0;
}
