// reuseaddr.cpp — TIME_WAIT bind failure, SO_REUSEADDR and SO_REUSEPORT.
// build: g++ -std=c++17 -O2 -Wall -Wextra reuseaddr.cpp -o reuseaddr
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace {

int make_socket() {
    return ::socket(AF_INET, SOCK_STREAM, 0);
}

bool bind_loopback(int fd, uint16_t port, bool reuseaddr, bool reuseport) {
    int one = 1;
    if (reuseaddr) {
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    }
    if (reuseport) {
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return ::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
}

uint16_t local_port(int fd) {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
    return ntohs(addr.sin_port);
}

int connect_to(uint16_t port) {
    const int fd = make_socket();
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

void report_bind(const char* label, int fd, uint16_t port, bool reuseaddr, bool reuseport) {
    errno = 0;
    const bool ok = bind_loopback(fd, port, reuseaddr, reuseport);
    std::printf("%-42s rc=%d errno=%d (%s)\n", label, ok ? 0 : -1,
                ok ? 0 : errno, ok ? "ok" : std::strerror(errno));
}

}  // namespace

int main() {
    const int lfd = make_socket();
    if (!bind_loopback(lfd, 0, true, false) || ::listen(lfd, 8) != 0) {
        std::perror("listen");
        return 1;
    }
    const uint16_t port = local_port(lfd);
    std::printf("listen port = %u\n", port);

    const int client = connect_to(port);
    if (client < 0) {
        std::perror("connect");
        return 1;
    }
    const int accepted = ::accept(lfd, nullptr, nullptr);
    if (accepted < 0) {
        std::perror("accept");
        return 1;
    }

    ::close(accepted);  // server closes first: this socket goes to TIME_WAIT
    char buf[16];
    ::recv(client, buf, sizeof(buf), 0);
    ::close(client);
    ::usleep(200 * 1000);
    ::close(lfd);

    std::printf("after server-side close, check: ss -tan state time-wait '( sport = :%u )'\n", port);

    const int no_reuse = make_socket();
    report_bind("bind without SO_REUSEADDR", no_reuse, port, false, false);
    ::close(no_reuse);

    const int reuse = make_socket();
    report_bind("bind with SO_REUSEADDR", reuse, port, true, false);
    if (::listen(reuse, 8) != 0) std::perror("listen reuse");

    const int second = make_socket();
    report_bind("second listener, only SO_REUSEADDR", second, port, true, false);
    ::close(second);
    ::close(reuse);

    const int rp1 = make_socket();
    const bool rp1_ok = bind_loopback(rp1, 0, true, true);
    const uint16_t rp_port = local_port(rp1);
    ::listen(rp1, 8);
    const int rp2 = make_socket();
    const bool rp2_ok = bind_loopback(rp2, rp_port, true, true);
    std::printf("%-42s first=%s second=%s port=%u\n",
                "SO_REUSEPORT pair on one port", rp1_ok ? "ok" : "fail",
                rp2_ok ? "ok" : "fail", rp_port);
    ::close(rp2);
    ::close(rp1);
    return 0;
}
