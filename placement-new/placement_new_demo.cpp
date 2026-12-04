// placement_new_demo.cpp
// g++ -std=c++17 -O0 -Wall -Wextra placement_new_demo.cpp -o placement_new_demo && ./placement_new_demo
//
// 验证 placement new 只构造不分配、必须显式调用析构，
// 以及 vector 在原始内存上直接构造元素、省掉默认构造 + 赋值。
#include <cstddef>
#include <cstdio>
#include <new>
#include <string>
#include <utility>
#include <vector>

// ---- 1. 在栈上的字节数组里构造对象 ----
struct Config {
    std::string host;
    int port;
    Config(std::string h, int p) : host(std::move(h)), port(p) {
        std::printf("[Config ctor] this=%p host=%s port=%d\n",
                    static_cast<void*>(this), host.c_str(), port);
    }
    ~Config() {
        std::printf("[Config dtor] this=%p host=%s\n",
                    static_cast<void*>(this), host.c_str());
    }
};

// ---- 2. 不调用析构，资源就不会释放 ----
struct Resource {
    char* data;
    static int live;
    explicit Resource(std::size_t n) : data(new char[n]) {
        ++live;
        std::printf("[Resource ctor] data=%p live=%d\n",
                    static_cast<void*>(data), live);
    }
    ~Resource() {
        --live;
        std::printf("[Resource dtor] data=%p live=%d\n",
                    static_cast<void*>(data), live);
        delete[] data;
    }
};
int Resource::live = 0;

// ---- 3. 统计构造/赋值/析构次数 ----
struct Counted {
    int v;
    static int ctor, assign, dtor;
    Counted() : v(0) { ++ctor; }
    explicit Counted(int x) : v(x) { ++ctor; }
    Counted(const Counted& o) : v(o.v) { ++ctor; }
    Counted& operator=(const Counted& o) {
        v = o.v;
        ++assign;
        return *this;
    }
    ~Counted() { ++dtor; }
    static void reset() { ctor = assign = dtor = 0; }
};
int Counted::ctor = 0;
int Counted::assign = 0;
int Counted::dtor = 0;

int main() {
    std::puts("=== 1. 在已有内存上构造 ===");
    alignas(Config) unsigned char buf[sizeof(Config)];
    Config* p = new (buf) Config("db01", 5432);
    std::printf("buf=%p  p=%p  inside=%s  sizeof(Config)=%zu\n",
                static_cast<void*>(buf), static_cast<void*>(p),
                reinterpret_cast<unsigned char*>(p) == buf ? "yes" : "no",
                sizeof(Config));
    std::puts("手动析构：p->~Config();");
    p->~Config();
    std::puts("析构完成，std::string 的缓冲区已由 ~Config 释放");

    std::puts("\n=== 2. 不调用析构：Resource 的堆内存不会归还 ===");
    alignas(Resource) unsigned char buf2[sizeof(Resource)];
    Resource* r = new (buf2) Resource(1024);
    std::printf("构造后：live=%d\n", Resource::live);
    std::puts("现在直接离开作用域，不调用 r->~Resource()");
    std::printf("离开后：live=%d（析构没有自动发生）\n", Resource::live);
    std::puts("补一次显式析构，收尾：r->~Resource();");
    r->~Resource();
    std::printf("显式析构后：live=%d\n", Resource::live);

    std::puts("\n=== 3. vector 扩容：直接构造 vs 默认构造 + 赋值 ===");
    {
        Counted::reset();
        std::vector<Counted> a;
        a.reserve(3);
        a.emplace_back(1);
        a.emplace_back(2);
        a.emplace_back(3);
        std::printf("emplace_back  : ctor=%d assign=%d dtor=%d\n",
                    Counted::ctor, Counted::assign, Counted::dtor);
    }
    {
        Counted::reset();
        std::vector<Counted> b;
        b.resize(3);
        b[0] = Counted(1);
        b[1] = Counted(2);
        b[2] = Counted(3);
        std::printf("resize + 赋值 : ctor=%d assign=%d dtor=%d\n",
                    Counted::ctor, Counted::assign, Counted::dtor);
    }
    return 0;
}
