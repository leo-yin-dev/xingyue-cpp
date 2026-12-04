// new_delete_demo.cpp
// g++ -std=c++17 -O0 -Wall -Wextra new_delete_demo.cpp -o new_delete_demo && ./new_delete_demo
//
// 验证 new/delete 的两步语义、operator new 与 malloc 的关系、
// nothrow 版本、new_handler，以及 new[] 的数组 cookie。
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <new>

static bool g_trace = false;
static std::size_t g_new_calls = 0;
static std::size_t g_new_bytes = 0;
static std::size_t g_new_array_calls = 0;
static std::size_t g_new_array_bytes = 0;

// ---- 替换全局 operator new / delete，统计并打印调用 ----
void* operator new(std::size_t n) {
    if (g_trace) std::printf("  [operator new]     size=%zu\n", n);
    for (;;) {
        if (void* p = std::malloc(n ? n : 1)) {
            ++g_new_calls;
            g_new_bytes += n;
            return p;
        }
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();  // 交给 new_handler，返回后重试
    }
}

void operator delete(void* p) noexcept {
    if (g_trace) std::printf("  [operator delete]\n");
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    if (g_trace) std::printf("  [operator delete]  (sized)\n");
    std::free(p);
}

void* operator new[](std::size_t n) {
    if (g_trace) std::printf("  [operator new[]]   size=%zu\n", n);
    for (;;) {
        if (void* p = std::malloc(n ? n : 1)) {
            ++g_new_array_calls;
            g_new_array_bytes += n;
            return p;
        }
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

void operator delete[](void* p) noexcept {
    if (g_trace) std::printf("  [operator delete[]]\n");
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept {
    if (g_trace) std::printf("  [operator delete[]] (sized)\n");
    std::free(p);
}

// ---- 用于观察构造/析构顺序的类型 ----
struct Widget {
    int id;
    explicit Widget(int v) : id(v) {
        std::printf("  Widget::Widget(%d)  this=%p\n", id, static_cast<void*>(this));
    }
    ~Widget() {
        std::printf("  Widget::~Widget()   id=%d this=%p\n", id, static_cast<void*>(this));
    }
};

// ---- 带非平凡析构的数组元素：会触发数组 cookie ----
static int g_dtor_calls = 0;

struct Tracked {
    int v;
    Tracked() : v(0) {}
    ~Tracked() { ++g_dtor_calls; }
};

// ---- 平凡析构的数组元素：GCC 不再额外存元素个数 ----
struct Plain {
    int v;
};

static int g_handler_calls = 0;
static void my_new_handler() {
    ++g_handler_calls;
    std::printf("  [new_handler] 第 %d 次被调用，没有内存了\n", g_handler_calls);
    throw std::bad_alloc();  // 也可以释放预留内存后 return，让 operator new 重试
}

int main() {
    std::puts("=== 1. new T 的两步：分配 + 构造 ===");
    g_trace = true;
    std::puts("执行：Widget* w = new Widget(42);");
    Widget* w = new Widget(42);
    g_trace = false;
    std::printf("w = %p\n", static_cast<void*>(w));

    std::puts("\n执行：delete w;");
    g_trace = true;
    delete w;
    g_trace = false;

    std::puts("\n手动展开同一件事：operator new + placement new + 显式析构 + operator delete");
    g_trace = true;
    void* mem = ::operator new(sizeof(Widget));
    Widget* w2 = new (mem) Widget(42);
    w2->~Widget();
    ::operator delete(mem);
    g_trace = false;

    std::puts("\n=== 2. 默认 operator new 的内存来自 malloc ===");
    int* pi = new int(7);
    std::printf("sizeof(int)=%zu  malloc_usable_size(new int)=%zu\n",
                sizeof(int), malloc_usable_size(pi));
    delete pi;

    std::puts("\n=== 3. nothrow 版本：失败返回 nullptr ===");
    Widget* ok = new (std::nothrow) Widget(7);
    std::printf("new (std::nothrow) Widget(7) -> %s\n", ok ? "non-null" : "nullptr");
    delete ok;

    const std::size_t huge = 1ULL << 46;  // 64 TiB
    void* bad = ::operator new(huge, std::nothrow);
    std::printf("operator new(64 TiB, nothrow) -> %s\n", bad ? "non-null" : "nullptr");
    ::operator delete(bad, std::nothrow);

    std::puts("\n=== 4. new_handler：operator new 失败时的兜底 ===");
    std::new_handler old = std::set_new_handler(my_new_handler);
    try {
        g_trace = true;
        void* p = ::operator new(huge);
        (void)p;
    } catch (const std::bad_alloc&) {
        g_trace = false;
        std::printf("caught std::bad_alloc, handler 被调用 %d 次\n", g_handler_calls);
    }
    std::set_new_handler(old);

    std::puts("\n=== 5. new[] 的数组 cookie（Itanium ABI / GCC） ===");
    std::printf("sizeof(Tracked)=%zu  sizeof(Plain)=%zu\n",
                sizeof(Tracked), sizeof(Plain));

    g_trace = true;
    Tracked* arr = new Tracked[5];
    g_trace = false;
    std::printf("Tracked[5]: 元素地址=%p\n", static_cast<void*>(arr));
    std::printf("cookie[-1] = %zu（元素个数）\n",
                reinterpret_cast<std::size_t*>(arr)[-1]);
    g_trace = true;
    delete[] arr;
    g_trace = false;
    std::printf("~Tracked 调用次数 = %d\n", g_dtor_calls);

    g_trace = true;
    Plain* pa = new Plain[5];
    g_trace = false;
    std::printf("Plain[5]: 元素地址=%p，没有 cookie 可读\n", static_cast<void*>(pa));
    g_trace = true;
    delete[] pa;
    g_trace = false;

    std::puts("\n=== 6. 本次进程总计 ===");
    std::printf("operator new   : %zu 次, %zu 字节\n", g_new_calls, g_new_bytes);
    std::printf("operator new[] : %zu 次, %zu 字节\n", g_new_array_calls, g_new_array_bytes);
    return 0;
}
