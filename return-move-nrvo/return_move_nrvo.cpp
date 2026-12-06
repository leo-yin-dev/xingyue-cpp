// return std::move 与 NRVO：一个字符串拼接“优化”的实测
// 编译：g++ -std=c++17 -O2 -Wall -Wextra -Werror return_move_nrvo.cpp -o return_move_nrvo
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Probe {
    static int ctor;
    static int copy;
    static int move;

    Probe() { ++ctor; }
    Probe(const Probe&) { ++copy; }
    Probe(Probe&&) noexcept { ++move; }

    static void reset() { ctor = copy = move = 0; }
    static void print(const char* tag) {
        std::printf("%-22s ctor=%d copy=%d move=%d\n", tag, ctor, copy, move);
    }
};

int Probe::ctor = 0;
int Probe::copy = 0;
int Probe::move = 0;

Probe make_good() {
    Probe p;
    return p;
}

Probe make_bad() {
    Probe p;
    return std::move(p);
}

template <class F>
double best_ns(F f, int repeats) {
    double best = 1e100;
    for (int r = 0; r < repeats; ++r) {
        const auto t0 = std::chrono::steady_clock::now();
        f();
        const auto t1 = std::chrono::steady_clock::now();
        const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
        if (ns < best) {
            best = ns;
        }
    }
    return best;
}

std::string build_good(int n) {
    std::string s;
    s.reserve(static_cast<std::size_t>(n) * 8);
    for (int i = 0; i < n; ++i) {
        s += "abcdefg";
    }
    return s;
}

std::string build_bad(int n) {
    std::string s;
    s.reserve(static_cast<std::size_t>(n) * 8);
    for (int i = 0; i < n; ++i) {
        s += "abcdefg";
    }
    return std::move(s);
}

std::string join_good(const std::vector<std::string>& parts) {
    std::size_t total = 0;
    for (const auto& p : parts) {
        total += p.size();
    }
    std::string out;
    out.reserve(total);
    for (const auto& p : parts) {
        out += p;
    }
    return out;
}

std::string join_bad(const std::vector<std::string>& parts) {
    std::string out;
    for (const auto& p : parts) {
        std::string tmp = out;
        tmp += p;
        out = std::move(tmp);
    }
    return out;
}

std::vector<std::string> make_parts(int n) {
    std::vector<std::string> parts;
    parts.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        parts.emplace_back("chunk-0123456789");
    }
    return parts;
}

}  // namespace

int main() {
    std::puts("== 1. 返回局部对象：NRVO vs return std::move ==");
    Probe::reset();
    {
        Probe a = make_good();
        (void)a;
    }
    Probe::print("return p (NRVO)");
    Probe::reset();
    {
        Probe b = make_bad();
        (void)b;
    }
    Probe::print("return std::move(p)");

    std::puts("\n== 2. 返回字符串：长字符串整体耗时 ==");
    {
        constexpr int N = 20000;
        const double good = best_ns([&] {
            std::string s = build_good(N);
            asm volatile("" : : "r"(s.data()) : "memory");
        }, 5);
        const double bad = best_ns([&] {
            std::string s = build_bad(N);
            asm volatile("" : : "r"(s.data()) : "memory");
        }, 5);
        std::printf("build_good=%.0f ns build_bad=%.0f ns ratio=%.2f\n",
                    good, bad, bad / good);
    }
    {
        constexpr int CALLS = 200000;
        const double good = best_ns([&] {
            for (int i = 0; i < CALLS; ++i) {
                std::string s = build_good(2);
                asm volatile("" : : "r"(s.data()) : "memory");
            }
        }, 5);
        const double bad = best_ns([&] {
            for (int i = 0; i < CALLS; ++i) {
                std::string s = build_bad(2);
                asm volatile("" : : "r"(s.data()) : "memory");
            }
        }, 5);
        std::printf("SSO   build_good=%.0f ns build_bad=%.0f ns ratio=%.2f\n",
                    good, bad, bad / good);
    }

    std::puts("\n== 3. 循环里 move 累加器：O(n) 变 O(n^2) ==");
    for (int n : {8, 10, 12, 20, 50, 100, 200, 400, 800}) {
        const std::vector<std::string> parts = make_parts(n);
        const int repeats = n <= 20 ? 500 : (n <= 50 ? 200 : 7);
        const double good = best_ns([&] {
            std::string s = join_good(parts);
            asm volatile("" : : "r"(s.data()) : "memory");
        }, repeats);
        const double bad = best_ns([&] {
            std::string s = join_bad(parts);
            asm volatile("" : : "r"(s.data()) : "memory");
        }, repeats);
        std::printf("n=%-4d good=%8.0f ns bad=%9.0f ns ratio=%5.2f\n",
                    n, good, bad, bad / good);
    }

    std::puts("\n== 4. move 之后继续用源对象 ==");
    {
        std::string a = "hello";
        std::string b = std::move(a);
        a += " world";
        std::printf("b=%s a=%s a.size=%zu\n", b.c_str(), a.c_str(), a.size());
    }

    return 0;
}
