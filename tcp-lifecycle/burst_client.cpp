// burst_client.cpp — fire N concurrent connects at host:port and report results.
// build: g++ -std=c++17 -O2 -Wall -Wextra burst_client.cpp -o burst_client
// usage: ./burst_client 127.0.0.1 9000 20
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int tcp_state(int fd) {
    tcp_info info{};
    socklen_t len = sizeof(info);
    if (getsockopt(fd, IPPROTO_TCP, TCP_INFO, &info, &len) != 0) return -1;
    return info.tcpi_state;
}

struct Result {
    int ok = 0;
    int state = -1;
};

void one_client(const char* host, uint16_t port, int wfd) {
    Result r;
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        ssize_t wr = ::write(wfd, &r, sizeof(r));
        (void)wr;
        _exit(1);
    }
    int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
        ssize_t wr = ::write(wfd, &r, sizeof(r));
        (void)wr;
        _exit(1);
    }

    int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (rc != 0 && errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        if (::poll(&p, 1, 3000) > 0) {
            int err = 0;
            socklen_t len = sizeof(err);
            ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
            rc = (err == 0) ? 0 : -1;
        }
    }
    r.ok = (rc == 0);
    r.state = tcp_state(fd);
    ssize_t wr = ::write(wfd, &r, sizeof(r));
    (void)wr;
    ::usleep(500 * 1000);
    ::close(fd);
    _exit(0);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s <host> <port> <count>\n", argv[0]);
        return 2;
    }
    const char* host = argv[1];
    const uint16_t port = static_cast<uint16_t>(std::atoi(argv[2]));
    const int count = std::atoi(argv[3]);
    if (count <= 0 || count > 1000) {
        std::fprintf(stderr, "count must be 1..1000\n");
        return 2;
    }

    int pipefd[2];
    if (::pipe(pipefd) != 0) { std::perror("pipe"); return 1; }
    for (int i = 0; i < count; ++i) {
        pid_t pid = ::fork();
        if (pid == 0) {
            ::close(pipefd[0]);
            one_client(host, port, pipefd[1]);
        }
    }
    ::close(pipefd[1]);

    std::vector<Result> results(static_cast<size_t>(count));
    size_t got = 0;
    while (got < results.size()) {
        ssize_t n = ::read(pipefd[0], &results[got], sizeof(Result));
        if (n <= 0) break;
        got += static_cast<size_t>(n) / sizeof(Result);
    }
    for (int i = 0; i < count; ++i) ::wait(nullptr);
    ::close(pipefd[0]);

    int ok = 0, syn_sent = 0, established = 0;
    for (const auto& r : results) {
        ok += r.ok;
        if (r.state == TCP_SYN_SENT) ++syn_sent;
        if (r.state == TCP_ESTABLISHED) ++established;
    }
    std::printf("connect ok: %d/%d, ESTABLISHED=%d, SYN_SENT=%d\n",
                ok, count, established, syn_sent);
    return ok == count ? 0 : 1;
}
