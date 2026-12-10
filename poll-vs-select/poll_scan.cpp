// poll_scan.cpp — select vs poll scan cost on the same idle fd set.
// build: g++ -std=c++17 -O2 -Wall -Wextra poll_scan.cpp -o poll_scan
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

void scan(int n, int rounds) {
    std::vector<int> fds;
    for (int i = 0; i < n; ++i) {
        const int fd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd < 0) {
            std::perror("eventfd");
            std::exit(1);
        }
        fds.push_back(fd);
    }
    const int maxfd = fds.back();

    fd_set rfds;
    timeval zero{0, 0};
    const double s0 = now_us();
    for (int r = 0; r < rounds; ++r) {
        FD_ZERO(&rfds);
        for (int fd : fds) FD_SET(fd, &rfds);
        zero = timeval{0, 0};
        if (::select(maxfd + 1, &rfds, nullptr, nullptr, &zero) < 0) {
            std::perror("select");
            std::exit(1);
        }
    }
    const double s1 = now_us();

    std::vector<pollfd> pfds;
    for (int fd : fds) pfds.push_back(pollfd{fd, POLLIN, 0});
    const double p0 = now_us();
    for (int r = 0; r < rounds; ++r) {
        if (::poll(pfds.data(), pfds.size(), 0) < 0) {
            std::perror("poll");
            std::exit(1);
        }
    }
    const double p1 = now_us();

    const double select_us = (s1 - s0) / rounds;
    const double poll_us = (p1 - p0) / rounds;
    std::printf("n=%-4d select=%7.2f us/round (%5.1f ns/fd)  "
                "poll=%7.2f us/round (%5.1f ns/fd)\n",
                n, select_us, select_us * 1000.0 / n,
                poll_us, poll_us * 1000.0 / n);

    for (int fd : fds) ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    const int rounds = argc > 1 ? std::atoi(argv[1]) : 1000;
    std::printf("idle eventfds, timeout=0, %d rounds\n", rounds);
    scan(100, rounds);
    scan(500, rounds);
    scan(1000, rounds);
    return 0;
}
