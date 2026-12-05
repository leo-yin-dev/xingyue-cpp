// shared_ptr 循环引用：一个 20 行的内存泄漏现场，以及 weak_ptr 修法
// g++ -std=c++17 -Wall -Wextra -O0 cycle_demo.cpp -o cycle_demo
// ./cycle_demo        # shared_ptr 双向引用，析构不触发
// ./cycle_demo fix    # prev 改成 weak_ptr，析构正常
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

struct SharedNode {
    std::string name;
    std::shared_ptr<SharedNode> next;
    std::shared_ptr<SharedNode> prev;
    explicit SharedNode(std::string n) : name(std::move(n)) {
        std::printf("  ctor %s\n", name.c_str());
    }
    ~SharedNode() { std::printf("  dtor %s\n", name.c_str()); }
};

struct WeakNode {
    std::string name;
    std::shared_ptr<WeakNode> next;
    std::weak_ptr<WeakNode> prev;
    explicit WeakNode(std::string n) : name(std::move(n)) {
        std::printf("  ctor %s\n", name.c_str());
    }
    ~WeakNode() { std::printf("  dtor %s\n", name.c_str()); }
};

void cycle_demo() {
    auto a = std::make_shared<SharedNode>("A");
    auto b = std::make_shared<SharedNode>("B");
    a->next = b;
    b->prev = a;
    std::printf("  A.use_count=%ld B.use_count=%ld\n",
                a.use_count(), b.use_count());
    std::puts("  leaving scope");
}

void weak_demo() {
    auto a = std::make_shared<WeakNode>("A");
    auto b = std::make_shared<WeakNode>("B");
    a->next = b;
    b->prev = a;
    std::printf("  A.use_count=%ld B.use_count=%ld prev.expired=%d\n",
                a.use_count(), b.use_count(), (int)b->prev.expired());
    if (auto locked = b->prev.lock()) {
        std::printf("  lock() -> %s, A.use_count=%ld\n",
                    locked->name.c_str(), locked.use_count());
    }
    std::puts("  leaving scope");
}

int main(int argc, char** argv) {
    const bool fix = argc > 1 && std::strcmp(argv[1], "fix") == 0;
    std::puts(fix ? "== weak_ptr 版 ==" : "== shared_ptr 版 ==");
    if (fix) weak_demo(); else cycle_demo();
    std::puts("  end of main");
    return 0;
}
