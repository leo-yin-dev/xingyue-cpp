// placement_delete_wrong.cpp
// g++ -std=c++17 -O0 -Wall -Wextra placement_delete_wrong.cpp -o placement_delete_wrong
// 故意用 delete 释放 placement new 的对象：free() 收到的是栈地址，进程 abort。
#include <cstdio>
#include <new>

struct Payload {
    int id;
    explicit Payload(int v) : id(v) {
        std::printf("[Payload ctor] id=%d this=%p\n", id, static_cast<void*>(this));
    }
    ~Payload() {
        std::printf("[Payload dtor] id=%d this=%p\n", id, static_cast<void*>(this));
    }
};

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    alignas(Payload) unsigned char buf[sizeof(Payload)];
    Payload* p = new (buf) Payload(1);
    std::printf("buf=%p p=%p\n", static_cast<void*>(buf), static_cast<void*>(p));
    std::puts("delete p;  // p 指向栈上的 buf，不是 operator new 分配的块");
    delete p;
    std::puts("这一行不会执行");
    return 0;
}
