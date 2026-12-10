// conn_bench.cpp — per-round scan cost of select vs poll on idle eventfds.
// build: g++ -std=c++17 -O2 -Wall -Wextra conn_bench.cpp -o conn_bench
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/select.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

double now_us() {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::micro>(tp).count();
}

void run(int n, int rounds) {
    std::vector<int> fds;
    fds.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const int fd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd < 0) {
            std::perror("eventfd");
            std::exit(1);
        }
        fds.push_back(fd);
    }
    const int maxfd = fds.back();
    if (maxfd >= FD_SETSIZE) {
        std::printf("n=%d maxfd=%d >= FD_SETSIZE, select skipped\n", n, maxfd);
    }

    fd_set rfds;
    timeval zero{0, 0};
    long select_errors = 0;
    const double s0 = now_us();
    for (int r = 0; r < rounds; ++r) {
        FD_ZERO(&rfds);
        for (int fd : fds) FD_SET(fd, &rfds);
        zero.tv_sec = 0;
        zero.tv_usec = 0;
        if (::select(maxfd + 1, &rfds, nullptr, nullptr, &zero) < 0) ++select_errors;
    }
    const double s1 = now_us();

    std::vector<pollfd> pfds;
    pfds.reserve(static_cast<std::size_t>(n));
    for (int fd : fds) pfds.push_back(pollfd{fd, POLLIN, 0});
    long poll_errors = 0;
    const double p0 = now_us();
    for (int r = 0; r < rounds; ++r) {
        if (::poll(pfds.data(), pfds.size(), 0) < 0) ++poll_errors;
    }
    const double p1 = now_us();

    std::printf("N=%-4d rounds=%d select=%8.2f us/round poll=%8.2f us/round "
                "ratio=%.2f select_err=%ld poll_err=%ld maxfd=%d\n",
                n, rounds, (s1 - s0) / rounds, (p1 - p0) / rounds,
                (s1 - s0) / (p1 - p0), select_errors, poll_errors, maxfd);

    for (int fd : fds) ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    const int rounds = argc > 1 ? std::atoi(argv[1]) : 1000;
    std::printf("idle eventfds, timeout=0, rebuild fd_set each round\n");
    run(100, rounds);
    run(500, rounds);
    run(1000, rounds);
    return 0;
}
