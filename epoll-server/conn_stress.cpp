// conn_stress.cpp — open idle connections and drive a small active set.
// build: g++ -std=c++17 -O2 -Wall -Wextra conn_stress.cpp -o conn_stress
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

constexpr std::size_t kReqSize = 64;

double now_us() {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::micro>(tp).count();
}

bool set_nonblocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

int connect_to(int port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void add_hist(std::vector<unsigned long long>& hist, double us) {
    const std::size_t idx = us < 0 ? 0 : static_cast<std::size_t>(us);
    if (idx < hist.size()) {
        ++hist[idx];
    } else {
        ++hist.back();
    }
}

unsigned long long percentile(const std::vector<unsigned long long>& hist,
                              double p, unsigned long long total) {
    const auto target = static_cast<unsigned long long>(p * total);
    unsigned long long acc = 0;
    for (std::size_t i = 0; i < hist.size(); ++i) {
        acc += hist[i];
        if (acc >= target) return i;
    }
    return hist.size() - 1;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 9609;
    int idle = 10000;
    int active = 100;
    int seconds = 5;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--idle") == 0 && i + 1 < argc) {
            idle = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--active") == 0 && i + 1 < argc) {
            active = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            seconds = std::atoi(argv[++i]);
        }
    }
    if (idle < 0 || active <= 0 || seconds <= 0) return 2;

    const int total = idle + active;
    std::vector<int> all;
    all.reserve(static_cast<std::size_t>(total));
    const double c0 = now_us();
    int failed = 0;
    for (int i = 0; i < total; ++i) {
        const int fd = connect_to(port);
        if (fd < 0) {
            ++failed;
            continue;
        }
        set_nonblocking(fd);
        all.push_back(fd);
    }
    const double c1 = now_us();
    std::printf("CONNECT idle=%d active=%d failed=%d elapsed_ms=%.1f\n",
                idle, active, failed, (c1 - c0) / 1000.0);
    std::fflush(stdout);

    if (static_cast<int>(all.size()) <= active) {
        for (int fd : all) ::close(fd);
        return 1;
    }

    std::vector<int> act(all.begin(), all.begin() + active);
    std::vector<std::size_t> send_off(static_cast<std::size_t>(active), 0);
    std::vector<std::size_t> recv_off(static_cast<std::size_t>(active), 0);
    std::vector<double> sent_at(static_cast<std::size_t>(active), 0);
    std::vector<bool> need_send(static_cast<std::size_t>(active), true);
    const char request[kReqSize] = {};
    char response[kReqSize];

    std::vector<unsigned long long> hist(20001, 0);
    unsigned long long completed = 0;
    unsigned long long errors = 0;
    const double deadline = now_us() + seconds * 1e6;

    while (now_us() < deadline) {
        std::vector<pollfd> pfds;
        pfds.reserve(act.size());
        for (std::size_t i = 0; i < act.size(); ++i) {
            if (act[i] < 0) continue;
            pfds.push_back(pollfd{act[i],
                                  static_cast<short>(need_send[i] ? POLLOUT : POLLIN),
                                  0});
        }
        if (pfds.empty()) break;
        const int rc = ::poll(pfds.data(), pfds.size(), 100);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (rc == 0) continue;

        std::size_t pi = 0;
        for (std::size_t i = 0; i < act.size(); ++i) {
            if (act[i] < 0) continue;
            const short rev = pfds[pi++].revents;
            if (rev == 0) continue;
            if ((rev & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                ::close(act[i]);
                act[i] = -1;
                ++errors;
                continue;
            }

            if (need_send[i] && (rev & POLLOUT) != 0) {
                while (send_off[i] < kReqSize) {
                    const ssize_t n = ::send(act[i], request + send_off[i],
                                             kReqSize - send_off[i], MSG_NOSIGNAL);
                    if (n > 0) {
                        send_off[i] += static_cast<std::size_t>(n);
                        continue;
                    }
                    if (n < 0 && errno == EINTR) continue;
                    break;
                }
                if (send_off[i] == kReqSize) {
                    send_off[i] = 0;
                    recv_off[i] = 0;
                    need_send[i] = false;
                    sent_at[i] = now_us();
                }
            }

            if (!need_send[i] && (rev & POLLIN) != 0) {
                while (recv_off[i] < kReqSize) {
                    const ssize_t n = ::recv(act[i], response + recv_off[i],
                                             kReqSize - recv_off[i], 0);
                    if (n > 0) {
                        recv_off[i] += static_cast<std::size_t>(n);
                        continue;
                    }
                    if (n == 0) {
                        ::close(act[i]);
                        act[i] = -1;
                        ++errors;
                        break;
                    }
                    if (errno == EINTR) continue;
                    break;
                }
                if (act[i] >= 0 && recv_off[i] == kReqSize) {
                    add_hist(hist, now_us() - sent_at[i]);
                    ++completed;
                    need_send[i] = true;
                }
            }
        }
    }

    const double elapsed = seconds;
    const double qps = completed / elapsed;
    std::printf("STRESS idle=%d active=%d seconds=%.2f completed=%llu errors=%llu "
                "qps=%.0f p50_us=%llu p99_us=%llu\n",
                idle, active, elapsed, completed, errors, qps,
                percentile(hist, 0.50, completed),
                percentile(hist, 0.99, completed));
    for (int fd : all) ::close(fd);
    return 0;
}
