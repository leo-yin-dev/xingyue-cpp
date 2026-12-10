// epoll_wait_cases.cpp — timeout, EINTR and thundering-herd experiments.
// build: g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread
//        epoll_wait_cases.cpp -o epoll_wait_cases
// usage:
//   ./epoll_wait_cases timeout
//   ./epoll_wait_cases eintr
//   ./epoll_wait_cases herd [--threads N] [--conns N] [--exclusive] [--port N]
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace {

double now_ms() {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(tp).count();
}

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

volatile sig_atomic_t g_alarms = 0;

void on_alarm(int) { ++g_alarms; }

int case_timeout() {
    const int epfd = ::epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) {
        std::perror("epoll_create1");
        return 1;
    }
    epoll_event evs[8];
    const int timeouts[] = {0, 200};
    for (int t : timeouts) {
        const double t0 = now_ms();
        const int rc = ::epoll_wait(epfd, evs, 8, t);
        const double dt = now_ms() - t0;
        std::printf("timeout=%d rc=%d elapsed_ms=%.2f\n", t, rc, dt);
    }
    ::close(epfd);
    return 0;
}

int case_eintr() {
    struct sigaction sa{};
    sa.sa_handler = on_alarm;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;  // no SA_RESTART: epoll_wait must return EINTR
    ::sigaction(SIGALRM, &sa, nullptr);

    itimerval it{};
    it.it_value.tv_usec = 100000;     // first alarm in 100 ms
    it.it_interval.tv_usec = 100000;  // then every 100 ms
    ::setitimer(ITIMER_REAL, &it, nullptr);

    const int epfd = ::epoll_create1(EPOLL_CLOEXEC);
    epoll_event evs[8];
    int eintr = 0;
    for (int round = 1; round <= 3; ++round) {
        const int rc = ::epoll_wait(epfd, evs, 8, -1);
        if (rc < 0 && errno == EINTR) {
            ++eintr;
            std::printf("round=%d rc=-1 errno=EINTR alarms=%d\n",
                        round, static_cast<int>(g_alarms));
            std::fflush(stdout);
            continue;
        }
        std::printf("round=%d unexpected rc=%d errno=%d\n", round, rc, errno);
        break;
    }

    itimerval off{};
    ::setitimer(ITIMER_REAL, &off, nullptr);
    ::usleep(150000);  // let any already-pending alarm fire before timing

    const double t0 = now_ms();
    int rc = 0;
    do {
        rc = ::epoll_wait(epfd, evs, 8, 100);
    } while (rc < 0 && errno == EINTR);
    const double dt = now_ms() - t0;
    std::printf("after-disable rc=%d elapsed_ms=%.2f eintr_total=%d\n",
                rc, dt, eintr);
    ::close(epfd);
    return 0;
}

struct HerdCounters {
    std::atomic<unsigned long> wakeups{0};
    std::atomic<unsigned long> accepted{0};
};

int case_herd(int threads_n, int conns, bool exclusive, int port, int gap_ms) {
    const int lfd = make_listener(port);
    if (lfd < 0) return 1;

    HerdCounters counters;
    std::atomic<int> ready{0};
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    threads.reserve(static_cast<std::size_t>(threads_n));
    std::vector<unsigned long> per_wake(static_cast<std::size_t>(threads_n), 0);
    std::vector<unsigned long> per_accept(static_cast<std::size_t>(threads_n), 0);
    std::vector<long> per_vcsw(static_cast<std::size_t>(threads_n), 0);

    for (int i = 0; i < threads_n; ++i) {
        threads.emplace_back([&, i]() {
            const std::size_t slot = static_cast<std::size_t>(i);
            rusage ru0{};
            ::getrusage(RUSAGE_THREAD, &ru0);
            const int epfd = ::epoll_create1(EPOLL_CLOEXEC);
            if (epfd < 0) return;
            epoll_event ev{};
            ev.events = static_cast<uint32_t>(EPOLLIN) |
                        (exclusive ? static_cast<uint32_t>(EPOLLEXCLUSIVE) : 0u);
            ev.data.fd = lfd;
            if (::epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev) != 0) {
                std::perror("epoll_ctl");
                ::close(epfd);
                return;
            }
            ready.fetch_add(1);
            epoll_event evs[16];
            while (!stop.load()) {
                const int rc = ::epoll_wait(epfd, evs, 16, 100);
                if (rc < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
                if (rc == 0) continue;
                counters.wakeups.fetch_add(1);
                ++per_wake[slot];
                for (;;) {
                    const int c = ::accept4(lfd, nullptr, nullptr,
                                            SOCK_NONBLOCK | SOCK_CLOEXEC);
                    if (c < 0) break;
                    counters.accepted.fetch_add(1);
                    ++per_accept[slot];
                    ::close(c);
                }
            }
            ::close(epfd);
            rusage ru1{};
            ::getrusage(RUSAGE_THREAD, &ru1);
            per_vcsw[slot] = ru1.ru_nvcsw - ru0.ru_nvcsw;
        });
    }

    while (ready.load() < threads_n) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::vector<int> clients;
    clients.reserve(static_cast<std::size_t>(conns));
    for (int i = 0; i < conns; ++i) {
        const int fd = connect_to(port);
        if (fd >= 0) clients.push_back(fd);
        std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    stop.store(true);
    for (auto& t : threads) t.join();
    for (int fd : clients) ::close(fd);
    ::close(lfd);

    const unsigned long w = counters.wakeups.load();
    const unsigned long a = counters.accepted.load();
    long vcsw_total = 0;
    std::printf("mode=%s threads=%d conns=%d gap_ms=%d\n",
                exclusive ? "EPOLLEXCLUSIVE" : "plain", threads_n, conns, gap_ms);
    std::printf("wakeups=%lu accepted=%lu wakeups_per_conn=%.2f\n",
                w, a, a == 0 ? 0.0 : static_cast<double>(w) / static_cast<double>(a));
    std::printf("per-thread wakeups:");
    for (unsigned long v : per_wake) std::printf(" %lu", v);
    std::printf("\nper-thread accepts:");
    for (unsigned long v : per_accept) std::printf(" %lu", v);
    std::printf("\nper-thread vcsw:");
    for (long v : per_vcsw) {
        std::printf(" %ld", v);
        vcsw_total += v;
    }
    std::printf("\nsched_wakeups_total=%ld sched_wakeups_per_conn=%.2f\n", vcsw_total,
                a == 0 ? 0.0 : static_cast<double>(vcsw_total) / static_cast<double>(a));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr,
                     "usage: %s timeout|eintr|herd [--threads N] [--conns N] "
                     "[--exclusive] [--port N]\n",
                     argv[0]);
        return 1;
    }
    const char* mode = argv[1];
    int threads_n = 4;
    int conns = 100;
    int gap_ms = 1;
    bool exclusive = false;
    int port = 9703;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            threads_n = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--conns") == 0 && i + 1 < argc) {
            conns = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--gap-ms") == 0 && i + 1 < argc) {
            gap_ms = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--exclusive") == 0) {
            exclusive = true;
        } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        }
    }
    if (std::strcmp(mode, "timeout") == 0) return case_timeout();
    if (std::strcmp(mode, "eintr") == 0) return case_eintr();
    if (std::strcmp(mode, "herd") == 0) {
        return case_herd(threads_n, conns, exclusive, port, gap_ms);
    }
    std::fprintf(stderr, "unknown mode: %s\n", mode);
    return 1;
}
