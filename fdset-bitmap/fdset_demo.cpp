// fdset_demo.cpp — fd_set bitmap, wrong nfds, and stale fd_set after select.
// build: g++ -std=c++17 -O2 -Wall -Wextra fdset_demo.cpp -o fdset_demo
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace {

void show_bitmap() {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(1, &set);
    FD_SET(3, &set);
    FD_SET(8, &set);
    const auto* bytes = reinterpret_cast<const unsigned char*>(&set);
    std::printf("sizeof(fd_set)=%zu bytes; set fds 1,3,8 -> byte[0]=0x%02x "
                "FD_ISSET(3)=%d FD_ISSET(4)=%d\n",
                sizeof(fd_set), bytes[0], FD_ISSET(3, &set) != 0,
                FD_ISSET(4, &set) != 0);
}

void wrong_nfds() {
    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        std::perror("socketpair");
        return;
    }
    const char byte = 'x';
    ::send(sv[0], &byte, 1, 0);

    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sv[1], &rfds);
    timeval zero{0, 0};
    const int bad = ::select(2, &rfds, nullptr, nullptr, &zero);

    FD_ZERO(&rfds);
    FD_SET(sv[1], &rfds);
    zero = timeval{0, 0};
    const int good = ::select(sv[1] + 1, &rfds, nullptr, nullptr, &zero);
    std::printf("wrong nfds=2: rc=%d; nfds=%d: rc=%d FD_ISSET=%d (data was ready)\n",
                bad, sv[1] + 1, good, FD_ISSET(sv[1], &rfds) != 0);

    char buf[8];
    ::recv(sv[1], buf, sizeof(buf), 0);
    ::close(sv[0]);
    ::close(sv[1]);
}

void stale_set() {
    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        std::perror("socketpair");
        return;
    }
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sv[1], &rfds);
    timeval zero{0, 0};
    const int first = ::select(sv[1] + 1, &rfds, nullptr, nullptr, &zero);

    const char byte = 'y';
    ::send(sv[0], &byte, 1, 0);
    zero = timeval{0, 0};
    const int stale = ::select(sv[1] + 1, &rfds, nullptr, nullptr, &zero);

    FD_ZERO(&rfds);
    FD_SET(sv[1], &rfds);
    zero = timeval{0, 0};
    const int rebuilt = ::select(sv[1] + 1, &rfds, nullptr, nullptr, &zero);
    std::printf("timeout first=%d; reuse stale set=%d; rebuild set=%d FD_ISSET=%d\n",
                first, stale, rebuilt, FD_ISSET(sv[1], &rfds) != 0);

    char buf[8];
    ::recv(sv[1], buf, sizeof(buf), 0);
    ::close(sv[0]);
    ::close(sv[1]);
}

}  // namespace

int main() {
    show_bitmap();
    wrong_nfds();
    stale_set();
    return 0;
}
