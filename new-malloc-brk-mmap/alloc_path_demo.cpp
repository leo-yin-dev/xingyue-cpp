// new 一次到底发生了什么：operator new -> malloc -> brk/mmap -> 缺页中断
// 编译：g++ -std=c++17 -O0 -Wall -Wextra -Werror alloc_path_demo.cpp -o alloc_path_demo
// 运行：./alloc_path_demo
#include <gnu/libc-version.h>
#include <malloc.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct Region {
    unsigned long long start;
    unsigned long long end;
    std::string path;
};

static std::vector<Region> rw_regions() {
    std::ifstream maps("/proc/self/maps");
    std::string line;
    std::vector<Region> out;
    while (std::getline(maps, line)) {
        std::istringstream iss(line);
        std::string range, perms, offset, dev, inode, path;
        iss >> range >> perms >> offset >> dev >> inode >> path;
        if (perms != "rw-p") continue;
        auto dash = range.find('-');
        Region r;
        r.start = std::stoull(range.substr(0, dash), nullptr, 16);
        r.end = std::stoull(range.substr(dash + 1), nullptr, 16);
        r.path = path;
        out.push_back(r);
    }
    return out;
}

static const char* locate(unsigned long long addr) {
    for (const auto& r : rw_regions()) {
        if (addr >= r.start && addr < r.end) {
            return r.path == "[heap]" ? "heap" : (r.path.empty() ? "anon mmap" : "file");
        }
    }
    return "unknown";
}

static long minflt() {
    struct rusage ru {};
    getrusage(RUSAGE_SELF, &ru);
    return ru.ru_minflt;
}

static long rss_pages() {
    std::ifstream statm("/proc/self/statm");
    long total = 0, resident = 0;
    statm >> total >> resident;
    return resident;
}

static void trim_heap() {
    mallopt(M_TRIM_THRESHOLD, 1);
    malloc_trim(0);
}

struct Tracked {
    static int next;
    int id;
    Tracked() : id(++next) { std::printf("  ctor %d\n", id); }
    ~Tracked() { std::printf("  dtor %d\n", id); }
};
int Tracked::next = 0;

int main() {
    const long page = sysconf(_SC_PAGESIZE);
    std::printf("[0] glibc %s, page=%ld\n", gnu_get_libc_version(), page);
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);

    std::printf("\n[1] 进程刚起来：小分配先用现成的堆空间\n");
    void* b0 = sbrk(0);
    void* first = std::malloc(64);
    void* b1 = sbrk(0);
    std::printf("  malloc(64): usable=%zu, sbrk %+ld B\n",
                malloc_usable_size(first),
                static_cast<long>(reinterpret_cast<char*>(b1) -
                                  reinterpret_cast<char*>(b0)));

    std::printf("\n[2] 请求大小 vs 实际去向（每次先收干净 top chunk）\n");
    mallopt(M_TOP_PAD, 0);
    const size_t sizes[] = {64, 1024, 64 * 1024, 127 * 1024,
                            131048, 131049, 128 * 1024, 1024 * 1024};
    std::vector<void*> keep;
    for (size_t size : sizes) {
        trim_heap();
        void* brk0 = sbrk(0);
        void* p = std::malloc(size);
        void* brk1 = sbrk(0);
        std::printf("  malloc(%7zu): %-9s brk %+7ld B, usable=%zu\n",
                    size, locate(reinterpret_cast<unsigned long long>(p)),
                    static_cast<long>(reinterpret_cast<char*>(brk1) -
                                      reinterpret_cast<char*>(brk0)),
                    malloc_usable_size(p));
        keep.push_back(p);
    }

    std::printf("\n[3] free 之后发生了什么\n");
    mallopt(M_TRIM_THRESHOLD, 128 * 1024);
    void* tail = std::malloc(96 * 1024);
    std::printf("  尾部再 malloc(96KB): 落在 %s\n",
                locate(reinterpret_cast<unsigned long long>(tail)));
    void* small = keep[3];  // 127KB，来自 brk 堆
    void* large = keep[6];  // 128KB，来自 mmap
    unsigned long long large_addr = reinterpret_cast<unsigned long long>(large);
    void* h0 = sbrk(0);
    std::free(small);
    void* h1 = sbrk(0);
    std::printf("  free(127KB heap): sbrk %+ld B\n",
                static_cast<long>(reinterpret_cast<char*>(h1) -
                                  reinterpret_cast<char*>(h0)));
    std::free(large);
    std::printf("  free(128KB mmap): 原地址还有映射? %s\n",
                std::strcmp(locate(large_addr), "unknown") == 0 ? "否" : "是");
    keep[3] = keep[6] = nullptr;
    std::free(tail);
    void* t0 = sbrk(0);
    trim_heap();
    void* t1 = sbrk(0);
    std::printf("  free 后 sbrk 不动，malloc_trim(0) 收回 %ld B\n",
                static_cast<long>(reinterpret_cast<char*>(t0) -
                                  reinterpret_cast<char*>(t1)));

    std::printf("\n[4] 缺页中断：malloc 只给虚拟地址\n");
    const size_t big = 64ULL * 1024 * 1024;
    long mf0 = minflt();
    long rss0 = rss_pages();
    char* p = static_cast<char*>(std::malloc(big));
    long mf1 = minflt();
    long rss1 = rss_pages();
    for (size_t i = 0; i < big; i += static_cast<size_t>(page)) p[i] = 1;
    long mf2 = minflt();
    long rss2 = rss_pages();
    std::printf("  malloc(64MB) 后：minflt +%ld, RSS +%ld 页\n", mf1 - mf0, rss1 - rss0);
    std::printf("  逐页写入后：   minflt +%ld, RSS +%ld 页（共 %zu 页）\n",
                mf2 - mf1, rss2 - rss1, big / static_cast<size_t>(page));
    std::free(p);

    std::printf("\n[5] new[] / delete[] 与构造析构\n");
    Tracked* arr = new Tracked[3];
    std::printf("  数组 cookie = %zu\n", reinterpret_cast<std::size_t*>(arr)[-1]);
    delete[] arr;

    for (void* q : keep) {
        if (q) std::free(q);
    }
    std::free(first);
    return 0;
}
