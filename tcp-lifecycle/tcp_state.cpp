// tcp_state.cpp — listen backlog=1, 20 simultaneous connects, show where they land.
// build: g++ -std=c++17 -O2 -Wall -Wextra tcp_state.cpp -o tcp_state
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

const char* state_name(int s) {
    switch (s) {
        case TCP_ESTABLISHED: return "ESTABLISHED";
        case TCP_SYN_SENT: return "SYN_SENT";
        case TCP_SYN_RECV: return "SYN_RECV";
        case TCP_FIN_WAIT1: return "FIN_WAIT1";
        case TCP_FIN_WAIT2: return "FIN_WAIT2";
        case TCP_TIME_WAIT: return "TIME_WAIT";
        case TCP_CLOSE: return "CLOSE";
        case TCP_CLOSE_WAIT: return "CLOSE_WAIT";
        case TCP_LAST_ACK: return "LAST_ACK";
        case TCP_LISTEN: return "LISTEN";
        case TCP_CLOSING: return "CLOSING";
        default: return "UNKNOWN";
    }
}

int tcp_state(int fd) {
    tcp_info info{};
    socklen_t len = sizeof(info);
    if (getsockopt(fd, IPPROTO_TCP, TCP_INFO, &info, &len) != 0) return -1;
    return info.tcpi_state;
}

struct Netstat {
    long long overflows = -1;
    long long drops = -1;
};

Netstat read_netstat() {
    Netstat out;
    FILE* f = std::fopen("/proc/net/netstat", "r");
    if (f == nullptr) return out;
    char line[8192];
    std::vector<std::string> names;
    bool in_tcpext = false;
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        std::vector<std::string> tok;
        char* save = nullptr;
        for (char* p = ::strtok_r(line, " \t\n", &save); p != nullptr;
             p = ::strtok_r(nullptr, " \t\n", &save)) {
            tok.emplace_back(p);
        }
        if (tok.empty()) continue;
        if (tok[0] == "TcpExt:") {
            if (!in_tcpext) {
                names.assign(tok.begin() + 1, tok.end());
                in_tcpext = true;
            } else {
                for (size_t i = 1; i < tok.size() && i - 1 < names.size(); ++i) {
                    if (names[i - 1] == "ListenOverflows") out.overflows = std::atoll(tok[i].c_str());
                    if (names[i - 1] == "ListenDrops") out.drops = std::atoll(tok[i].c_str());
                }
                in_tcpext = false;
            }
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

struct ClientResult {
    int connect_ok = 0;
    int state_syn = -1;
    int state_done = -1;
};

void run_client(uint16_t port, int wfd) {
    ClientResult r;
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
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    r.state_syn = tcp_state(fd);
    if (rc == 0) {
        r.connect_ok = 1;
    } else if (errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        if (::poll(&p, 1, 3000) > 0) {
            int err = 0;
            socklen_t len = sizeof(err);
            ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
            if (err == 0) r.connect_ok = 1;
        }
    }
    r.state_done = tcp_state(fd);
    ssize_t wr = ::write(wfd, &r, sizeof(r));
    (void)wr;

    if (r.connect_ok) {
        const char msg[] = "x";
        (void)::send(fd, msg, 1, MSG_NOSIGNAL);
    }
    ::usleep(1500 * 1000);
    ::close(fd);
    _exit(0);
}

}  // namespace

int main() {
    Netstat before = read_netstat();
    const long somaxconn = read_sysctl("/proc/sys/net/core/somaxconn");
    const long syncookies = read_sysctl("/proc/sys/net/ipv4/tcp_syncookies");

    int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { std::perror("socket"); return 1; }
    int one = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::perror("bind"); return 1;
    }
    if (::listen(lfd, 1) != 0) { std::perror("listen"); return 1; }
    socklen_t alen = sizeof(addr);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &alen);

    std::printf("somaxconn=%ld tcp_syncookies=%ld backlog=1 port=%u\n",
                somaxconn, syncookies, ntohs(addr.sin_port));
    std::printf("server listen fd state: %s\n", state_name(tcp_state(lfd)));

    constexpr int kClients = 20;
    int pipefd[2];
    if (::pipe(pipefd) != 0) { std::perror("pipe"); return 1; }
    for (int i = 0; i < kClients; ++i) {
        pid_t pid = ::fork();
        if (pid == 0) {
            ::close(pipefd[0]);
            ::close(lfd);
            run_client(ntohs(addr.sin_port), pipefd[1]);
        }
    }
    ::close(pipefd[1]);

    ::usleep(800 * 1000);

    int flags = ::fcntl(lfd, F_GETFL, 0);
    ::fcntl(lfd, F_SETFL, flags | O_NONBLOCK);
    std::vector<int> accepted;
    const int kQueueCap = 2;  // backlog + 1 on Linux
    while (static_cast<int>(accepted.size()) < kQueueCap) {
        int c = ::accept(lfd, nullptr, nullptr);
        if (c < 0) break;
        std::printf("accept #%zu state=%s\n", accepted.size() + 1, state_name(tcp_state(c)));
        accepted.push_back(c);
    }

    std::vector<ClientResult> results(kClients);
    size_t got = 0;
    while (got < results.size()) {
        ssize_t n = ::read(pipefd[0], &results[got], sizeof(ClientResult));
        if (n <= 0) break;
        got += static_cast<size_t>(n) / sizeof(ClientResult);
    }
    for (int i = 0; i < kClients; ++i) ::wait(nullptr);

    int ok = 0, syn_sent = 0, established = 0;
    for (const auto& r : results) {
        ok += r.connect_ok;
        if (r.state_done == TCP_SYN_SENT) ++syn_sent;
        if (r.state_done == TCP_ESTABLISHED) ++established;
    }
    Netstat after = read_netstat();
    std::printf("clients connect() ok: %d/%d (done state ESTABLISHED=%d SYN_SENT=%d)\n",
                ok, kClients, established, syn_sent);
    std::printf("server accepted: %zu\n", accepted.size());
    std::printf("ListenOverflows delta: %lld\n", after.overflows - before.overflows);
    std::printf("ListenDrops delta: %lld\n", after.drops - before.drops);

    for (int fd : accepted) ::close(fd);
    ::close(lfd);
    ::close(pipefd[0]);
    return 0;
}
