// mmap_cost.cpp — mmap 一个 469MB 文件，到底花了什么
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror mmap_cost.cpp -o mmap_cost
// 运行: ./mmap_cost model.gguf
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <chrono>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

void mem(const char* tag) {
    FILE* f = std::fopen("/proc/self/status", "r");
    if (!f) return;
    char line[256];
    long vm = 0, rss = 0;
    while (std::fgets(line, sizeof line, f)) {
        if (std::strncmp(line, "VmSize:", 7) == 0) std::sscanf(line + 7, "%ld", &vm);
        if (std::strncmp(line, "VmRSS:", 6) == 0) std::sscanf(line + 6, "%ld", &rss);
    }
    std::fclose(f);
    std::printf("%-24s VmSize %9ld kB   VmRSS %9ld kB\n", tag, vm, rss);
}

double now_us() {
    using namespace std::chrono;
    return static_cast<double>(
        duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()) / 1000.0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s model.gguf\n", argv[0]); return 2; }
    const int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { std::perror("open"); return 2; }
    struct stat st{};
    if (fstat(fd, &st) != 0) { std::perror("fstat"); return 2; }
    const size_t fsize = static_cast<size_t>(st.st_size);
    std::printf("file: %s (%zu bytes)\n", argv[1], fsize);

    mem("before mmap");

    double t0 = now_us();
    void* m = mmap(nullptr, fsize, PROT_READ, MAP_PRIVATE, fd, 0);
    double t1 = now_us();
    if (m == MAP_FAILED) { std::perror("mmap"); return 2; }
    std::printf("mmap %zu bytes: %.1f us\n", fsize, t1 - t0);

    mem("after mmap");

    volatile uint64_t sum = 0;
    t0 = now_us();
    for (size_t i = 0; i < 4096 && i < fsize; ++i) {
        sum += static_cast<const uint8_t*>(m)[i];
    }
    t1 = now_us();
    std::printf("touch first 4KB: %.2f us\n", t1 - t0);

    mem("after first page");

    struct rusage r0{}, r1{};
    getrusage(RUSAGE_SELF, &r0);
    t0 = now_us();
    uint64_t pages = 0;
    for (size_t off = 0; off < fsize; off += 4096) {
        sum += static_cast<const uint8_t*>(m)[off];
        ++pages;
    }
    t1 = now_us();
    getrusage(RUSAGE_SELF, &r1);
    std::printf("touch every page: %" PRIu64 " pages, %.1f ms, faults +%ld minor / +%ld major\n",
                pages, (t1 - t0) / 1000.0, r1.ru_minflt - r0.ru_minflt,
                r1.ru_majflt - r0.ru_majflt);

    mem("after full touch");

    const int fd2 = open(argv[1], O_RDONLY);
    if (fd2 < 0) { std::perror("open2"); return 2; }
    char* buf = static_cast<char*>(std::malloc(fsize));
    getrusage(RUSAGE_SELF, &r0);
    t0 = now_us();
    size_t got = 0;
    while (got < fsize) {
        const ssize_t n = read(fd2, buf + got, fsize - got);
        if (n <= 0) break;
        got += static_cast<size_t>(n);
    }
    t1 = now_us();
    getrusage(RUSAGE_SELF, &r1);
    std::printf("read() whole file: %zu bytes, %.1f ms, faults +%ld minor / +%ld major\n",
                got, (t1 - t0) / 1000.0, r1.ru_minflt - r0.ru_minflt,
                r1.ru_majflt - r0.ru_majflt);

    mem("after read()");
    std::printf("sample byte: %u\n", static_cast<unsigned>(buf[0]));
    (void)sum;
    return 0;
}
