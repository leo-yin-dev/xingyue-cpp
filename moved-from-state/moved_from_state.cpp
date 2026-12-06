// std::move 之后对象还能用吗？moved-from 状态与 SSO/堆字符串的移动成本
// 编译：g++ -std=c++17 -O2 -Wall -Wextra -Werror moved_from_state.cpp -o moved_from_state
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Box {
    int value;

    explicit Box(int v) : value(v) {}

    Box(const Box&) = default;

    Box(Box&& other) noexcept : value(other.value) {
        other.value = -1;
    }

    Box& operator=(const Box&) = default;

    Box& operator=(Box&& other) noexcept {
        if (this != &other) {
            value = other.value;
            other.value = -1;
        }
        return *this;
    }
};

template <class F>
double bench_ns(F f, int iters) {
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
        f();
        asm volatile("" ::: "memory");
    }
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
}

void show_library_types() {
    std::puts("== 标准库类型的 moved-from ==");

    std::string s = "hello";
    std::string t = std::move(s);
    std::printf("string(SSO)  : t=%-5s s.size=%zu s.empty=%d\n",
                t.c_str(), s.size(), static_cast<int>(s.empty()));
    s = "reused";
    std::printf("string reuse : s=%-6s s.size=%zu\n", s.c_str(), s.size());

    std::string big(64, 'x');
    std::string big2 = std::move(big);
    std::printf("string(heap) : big2.size=%zu big.size=%zu\n", big2.size(), big.size());

    std::vector<int> v{1, 2, 3};
    std::vector<int> w = std::move(v);
    std::printf("vector       : w.size=%zu v.size=%zu v.empty=%d\n",
                w.size(), v.size(), static_cast<int>(v.empty()));
    v.push_back(9);
    std::printf("vector reuse : v.size=%zu v[0]=%d\n", v.size(), v[0]);

    std::unique_ptr<int> p = std::make_unique<int>(7);
    std::unique_ptr<int> q = std::move(p);
    std::printf("unique_ptr   : q=%d p==nullptr=%d\n",
                *q, static_cast<int>(p == nullptr));

    std::shared_ptr<int> sp = std::make_shared<int>(8);
    std::shared_ptr<int> sq = std::move(sp);
    std::printf("shared_ptr   : sq.use_count=%ld sp==nullptr=%d\n",
                static_cast<long>(sq.use_count()), static_cast<int>(sp == nullptr));

    std::optional<std::string> o = std::string("opt");
    std::optional<std::string> o2 = std::move(o);
    std::printf("optional     : o.has_value=%d o->size=%zu o2->size=%zu\n",
                static_cast<int>(o.has_value()), o->size(), o2->size());
}

void show_custom_type() {
    std::puts("\n== 自定义类型的 moved-from ==");
    Box a(42);
    Box b = std::move(a);
    std::printf("a.value=%d b.value=%d\n", a.value, b.value);
    a.value = 100;
    std::printf("a reused: a.value=%d\n", a.value);
}

void benchmark() {
    std::puts("\n== 移动 vs 拷贝（两次赋值/轮） ==");
    volatile std::size_t sink = 0;

    {
        std::string a(15, 'a');
        std::string b;
        const double ns = bench_ns([&] {
            b = std::move(a);
            a = std::move(b);
            sink += a.size();
        }, 2000000);
        const double ns_copy = bench_ns([&] {
            b = a;
            a = b;
            sink += a.size();
        }, 2000000);
        std::printf("SSO  15B: move=%.1f ns copy=%.1f ns ratio=%.2f\n",
                    ns, ns_copy, ns / ns_copy);
    }

    {
        std::string a(4096, 'a');
        std::string b;
        const double ns = bench_ns([&] {
            b = std::move(a);
            a = std::move(b);
            sink += a.size();
        }, 200000);
        const double ns_copy = bench_ns([&] {
            b = a;
            a = b;
            sink += a.size();
        }, 200000);
        std::printf("heap 4KB: move=%.1f ns copy=%.1f ns ratio=%.2f\n",
                    ns, ns_copy, ns / ns_copy);
    }

    std::printf("sink=%zu\n", static_cast<std::size_t>(sink));
}

}  // namespace

int main() {
    show_library_types();
    show_custom_type();
    benchmark();
    return 0;
}
