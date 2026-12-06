// backlog_probe.cpp — run backlog = 0/1/5/128 with 50 concurrent connects.
// build: g++ -std=c++17 -O2 -Wall -Wextra backlog_probe.cpp -o backlog_probe
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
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

struct Netstat {
    long long overflows = -1;
};

Netstat read_netstat() {
    Netstat out;
    FILE* f = std::fopen("/proc/net/netstat", "r");
    if (f == nullptr) return out;
    char line[8192];
    std::vector<std::string> names;
    bool want_values = false;
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        std::vector<std::string> tok;
        char* save = nullptr;
        for (char* p = ::strtok_r(line, " \t\n", &save); p != nullptr;
             p = ::strtok_r(nullptr, " \t\n", &save)) {
            tok.emplace_back(p);
        }
        if (tok.empty() || tok[0] != "TcpExt:") continue;
        if (!want_values) {
            names.assign(tok.begin() + 1, tok.end());
            want_values = true;
        } else {
            for (size_t i = 1; i < tok.size() && i - 1 < names.size(); ++i) {
                if (names[i - 1] == "ListenOverflows") out.overflows = std::atoll(tok[i].c_str());
            }
            want_values = false;
        }
    }
    std::fclose(f);
    return out;
}

long read_sysctl(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (f == nullptr) return -1;
    long v = -1;
    if (std::fscanf(f, "%ld", &v) != 1) v = -1;
    std::fclose(f);
    return v;
}

int connect_once(uint16_t port, int timeout_ms) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (rc != 0 && errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        if (::poll(&p, 1, timeout_ms) > 0) {
            int err = 0;
            socklen_t len = sizeof(err);
            ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
            rc = (err == 0) ? 0 : -1;
        }
    }
    ::usleep(300 * 1000);
    ::close(fd);
    return rc == 0 ? 1 : 0;
}

struct Run {
    int backlog = 0;
    int connect_ok = 0;
    int accepted = 0;
    long long overflows = 0;
};

Run run_case(int backlog, int clients) {
    Run r;
    r.backlog = backlog;
    Netstat before = read_netstat();

    int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind");
        return r;
    }
    if (::listen(lfd, backlog) != 0) {
        std::perror("listen");
        return r;
    }
    socklen_t alen = sizeof(addr);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &alen);

    int pipefd[2];
    if (::pipe(pipefd) != 0) { std::perror("pipe"); return r; }
    for (int i = 0; i < clients; ++i) {
        pid_t pid = ::fork();
        if (pid == 0) {
            ::close(pipefd[0]);
            ::close(lfd);
            int ok = connect_once(ntohs(addr.sin_port), 2000);
            ssize_t wr = ::write(pipefd[1], &ok, sizeof(ok));
            (void)wr;
            _exit(0);
        }
    }
    ::close(pipefd[1]);

    ::usleep(500 * 1000);
    int flags = ::fcntl(lfd, F_GETFL, 0);
    ::fcntl(lfd, F_SETFL, flags | O_NONBLOCK);
    std::vector<int> held;
    for (;;) {
        int c = ::accept(lfd, nullptr, nullptr);
        if (c < 0) break;
        held.push_back(c);
    }
    r.accepted = static_cast<int>(held.size());

    for (int i = 0; i < clients; ++i) {
        int ok = 0;
        ssize_t n = ::read(pipefd[0], &ok, sizeof(ok));
        if (n == static_cast<ssize_t>(sizeof(ok))) r.connect_ok += ok;
    }
    for (int i = 0; i < clients; ++i) ::wait(nullptr);

    Netstat after = read_netstat();
    r.overflows = after.overflows - before.overflows;

    for (int fd : held) ::close(fd);
    ::close(lfd);
    ::close(pipefd[0]);
    return r;
}

}  // namespace

int main() {
    const long somaxconn = read_sysctl("/proc/sys/net/core/somaxconn");
    const int clients = 50;
    std::printf("somaxconn=%ld, clients per case=%d\n", somaxconn, clients);
    std::printf("%-8s %-10s %-10s %-16s\n", "backlog", "connect_ok", "accepted", "ListenOverflows+");
    for (int backlog : {0, 1, 5, 128}) {
        Run r = run_case(backlog, clients);
        std::printf("%-8d %-10d %-10d %-16lld\n",
                    r.backlog, r.connect_ok, r.accepted, r.overflows);
    }
    return 0;
}
