// fd_limit.cpp — FD_SET(1024) writes past a 1024-bit fd_set.
// build normal : g++ -std=c++17 -O2 -Wall -Wextra fd_limit.cpp -o fd_limit
// build with ASan: g++ -std=c++17 -O1 -g -fsanitize=address
//                  -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 fd_limit.cpp -o fd_limit_asan
#include <sys/select.h>

#include <cstdio>

int main() {
    fd_set set;
    FD_ZERO(&set);
    std::printf("FD_SETSIZE=%d sizeof(fd_set)=%zu bytes (%zu bits)\n",
                FD_SETSIZE, sizeof(fd_set), sizeof(fd_set) * 8);
    FD_SET(1023, &set);
    std::printf("FD_SET(1023) ok, bit %d is inside the last byte\n", 1023);
    std::fflush(stdout);
    FD_SET(1024, &set);
    std::printf("FD_SET(1024) ok\n");
    return 0;
}
