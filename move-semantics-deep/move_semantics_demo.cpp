// C++ 移动语义：右值引用、引用折叠、Rule of Five、noexcept 与完美转发
// 编译：g++ -std=c++17 -O0 -Wall -Wextra -Werror move_semantics_demo.cpp -o move_semantics_demo
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

struct Counters {
    static int copy_ctor;
    static int move_ctor;
    static int copy_assign;
    static int move_assign;

    static void reset() {
        copy_ctor = move_ctor = copy_assign = move_assign = 0;
    }
    static void print(const char* tag) {
        std::printf("%s: copy_ctor=%d move_ctor=%d copy_assign=%d move_assign=%d\n",
                    tag, copy_ctor, move_ctor, copy_assign, move_assign);
    }
};

int Counters::copy_ctor = 0;
int Counters::move_ctor = 0;
int Counters::copy_assign = 0;
int Counters::move_assign = 0;

class Buffer {
public:
    explicit Buffer(std::size_t n = 0) : n_(n), data_(n ? new char[n] : nullptr) {}

    Buffer(const Buffer& other)
        : n_(other.n_), data_(other.n_ ? new char[other.n_] : nullptr) {
        if (data_ != nullptr) {
            std::memcpy(data_, other.data_, n_);
        }
        ++Counters::copy_ctor;
    }

    Buffer& operator=(const Buffer& other) {
        if (this != &other) {
            Buffer tmp(other);
            swap(tmp);
        }
        ++Counters::copy_assign;
        return *this;
    }

    Buffer(Buffer&& other) noexcept : n_(other.n_), data_(other.data_) {
        other.n_ = 0;
        other.data_ = nullptr;
        ++Counters::move_ctor;
    }

    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) {
            delete[] data_;
            n_ = other.n_;
            data_ = other.data_;
            other.n_ = 0;
            other.data_ = nullptr;
        }
        ++Counters::move_assign;
        return *this;
    }

    ~Buffer() { delete[] data_; }

    std::size_t size() const { return n_; }

private:
    void swap(Buffer& other) noexcept {
        std::swap(n_, other.n_);
        std::swap(data_, other.data_);
    }

    std::size_t n_;
    char* data_;
};

// 与 Buffer 唯一差别：移动构造没有 noexcept。
class SlowBuffer {
public:
    explicit SlowBuffer(std::size_t n = 0) : n_(n), data_(n ? new char[n] : nullptr) {}

    SlowBuffer(const SlowBuffer& other)
        : n_(other.n_), data_(other.n_ ? new char[other.n_] : nullptr) {
        if (data_ != nullptr) {
            std::memcpy(data_, other.data_, n_);
        }
        ++Counters::copy_ctor;
    }

    SlowBuffer& operator=(const SlowBuffer& other) {
        if (this != &other) {
            SlowBuffer tmp(other);
            swap(tmp);
        }
        ++Counters::copy_assign;
        return *this;
    }

    SlowBuffer(SlowBuffer&& other) : n_(other.n_), data_(other.data_) {
        other.n_ = 0;
        other.data_ = nullptr;
        ++Counters::move_ctor;
    }

    SlowBuffer& operator=(SlowBuffer&& other) {
        if (this != &other) {
            delete[] data_;
            n_ = other.n_;
            data_ = other.data_;
            other.n_ = 0;
            other.data_ = nullptr;
        }
        ++Counters::move_assign;
        return *this;
    }

    ~SlowBuffer() { delete[] data_; }

    std::size_t size() const { return n_; }

private:
    void swap(SlowBuffer& other) noexcept {
        std::swap(n_, other.n_);
        std::swap(data_, other.data_);
    }

    std::size_t n_;
    char* data_;
};

template <class T>
void grow_vector(const char* tag) {
    Counters::reset();
    {
        std::vector<T> v;
        v.reserve(1);
        for (int i = 0; i < 8; ++i) {
            v.emplace_back(16);
        }
    }
    Counters::print(tag);
}

template <class T>
const char* deduce_type(T&&) {
    return __PRETTY_FUNCTION__;
}

void sink(const std::string& s) {
    std::printf("  sink(const string&) size=%zu\n", s.size());
}

void sink(std::string&& s) {
    std::printf("  sink(string&&) size=%zu\n", s.size());
}

template <class T>
void relay_ok(T&& x) {
    sink(std::forward<T>(x));
}

template <class T>
void relay_bad(T&& x) {
    sink(x);
}

void consume(std::string s) {
    std::printf("  consume(string) size=%zu\n", s.size());
}

template <class T>
void relay_steal(T&& x) {
    consume(std::move(x));
}

}  // namespace

int main() {
    std::puts("== 1. 引用折叠 ==");
    using LRef = int&;
    using RRef = int&&;
    static_assert(std::is_same_v<LRef&, int&>);
    static_assert(std::is_same_v<LRef&&, int&>);
    static_assert(std::is_same_v<RRef&, int&>);
    static_assert(std::is_same_v<RRef&&, int&&>);
    std::puts("LRef&  = int&   LRef&& = int&   RRef&  = int&   RRef&& = int&&");

    int x = 7;
    std::printf("deduce(x)  -> %s\n", deduce_type(x));
    std::printf("deduce(7)  -> %s\n", deduce_type(7));

    std::puts("\n== 2. Rule of Five ==");
    {
        Buffer a(8);
        Buffer b(4);
        std::printf("before: a=%zu b=%zu\n", a.size(), b.size());
        b = std::move(a);
        std::printf("after : a=%zu b=%zu\n", a.size(), b.size());
        Counters::print("move assign");
    }

    std::puts("\n== 3. noexcept 移动构造与 vector 扩容 ==");
    grow_vector<Buffer>("Buffer      (move noexcept)");
    grow_vector<SlowBuffer>("SlowBuffer  (move not noexcept)");

    std::puts("\n== 4. 完美转发 ==");
    {
        std::string lv = "lvalue";
        std::printf("relay_ok(lv)\n");
        relay_ok(lv);
        std::printf("relay_ok(string(\"rvalue\"))\n");
        relay_ok(std::string("rvalue"));
        const std::string clv = "const-lvalue";
        std::printf("relay_ok(clv)\n");
        relay_ok(clv);

        std::printf("relay_bad(string(\"rvalue\"))\n");
        relay_bad(std::string("rvalue"));

        std::string victim = "will-be-moved";
        std::printf("relay_steal(victim) before size=%zu\n", victim.size());
        relay_steal(victim);
        std::printf("relay_steal(victim) after  size=%zu\n", victim.size());
    }

    return 0;
}
