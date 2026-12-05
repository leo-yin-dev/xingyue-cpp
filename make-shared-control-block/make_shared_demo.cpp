// make_shared 与 shared_ptr(new T)：分配次数、weak_ptr 存活期的内存回收
// g++ -std=c++17 -Wall -Wextra -O0 make_shared_demo.cpp -o make_shared_demo
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>

static long g_allocs = 0;
static long g_frees = 0;

void* operator new(std::size_t n) {
    ++g_allocs;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept {
    if (p) {
        ++g_frees;
        std::free(p);
    }
}

void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }

struct Widget {
    int id;
    char tag[32];
    explicit Widget(int i) : id(i), tag{"widget-data"} {
        std::printf("  ctor %d\n", id);
    }
    ~Widget() { std::printf("  dtor %d\n", id); }
};

void make_shared_case() {
    const long a0 = g_allocs, f0 = g_frees;
    std::puts("[make_shared<Widget>]");
    {
        auto sp = std::make_shared<Widget>(1);
        std::weak_ptr<Widget> wp = sp;
        std::printf("  sizeof(sp)=%zu allocs=%ld frees=%ld\n",
                    sizeof(sp), g_allocs - a0, g_frees - f0);
        sp.reset();
        std::printf("  sp.reset(): expired=%d allocs=%ld frees=%ld\n",
                    (int)wp.expired(), g_allocs - a0, g_frees - f0);
    }
    std::printf("  weak gone : allocs=%ld frees=%ld\n\n", g_allocs - a0, g_frees - f0);
}

void separate_case() {
    const long a0 = g_allocs, f0 = g_frees;
    std::puts("[shared_ptr<Widget>(new Widget)]");
    {
        std::shared_ptr<Widget> sp(new Widget(2));
        std::weak_ptr<Widget> wp = sp;
        std::printf("  sizeof(sp)=%zu allocs=%ld frees=%ld\n",
                    sizeof(sp), g_allocs - a0, g_frees - f0);
        sp.reset();
        std::printf("  sp.reset(): expired=%d allocs=%ld frees=%ld\n",
                    (int)wp.expired(), g_allocs - a0, g_frees - f0);
    }
    std::printf("  weak gone : allocs=%ld frees=%ld\n\n", g_allocs - a0, g_frees - f0);
}

int main() {
    std::printf("sizeof(shared_ptr<Widget>)=%zu sizeof(weak_ptr<Widget>)=%zu\n\n",
                sizeof(std::shared_ptr<Widget>), sizeof(std::weak_ptr<Widget>));
    make_shared_case();
    separate_case();
    return 0;
}
