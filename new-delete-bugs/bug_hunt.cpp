// bug_hunt.cpp
// g++ -std=c++17 -g -O1 -fsanitize=address bug_hunt.cpp -o bug_hunt
// ./bug_hunt 1   # new[] 配 delete
// ./bug_hunt 2   # 基类没有虚析构，却 delete[] 派生数组
// ./bug_hunt 3   # new 之后抛异常，delete 走不到
// ./bug_hunt 4   # 数组长度算错一位，循环越界
//
// 四个 bug 故意放在四个函数里，一次只跑一个，方便 ASan 分别给出报告。
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

struct Tracked {
    int v;
    ~Tracked() {}
};

void bug1_new_array_delete() {
    Tracked* a = new Tracked[4];
    std::puts("delete a;  // new[] 配了 delete");
    delete a;
}

struct Base {
    ~Base() {}
};

struct Derived : Base {
    std::string tag;
};

void bug2_base_delete() {
    Base* b = new Derived[4];
    std::puts("delete[] b;  // Base 的析构不是 virtual");
    delete[] b;
}

void bug3_leak_on_throw() {
    std::string* s = new std::string(100, 'x');
    if (s->size() == 100) {
        throw std::runtime_error("提前返回");
    }
    delete s;
}

void bug4_off_by_one() {
    int* p = new int[4];
    for (int i = 0; i <= 4; ++i) {
        p[i] = i;
    }
    std::printf("p[0]=%d p[3]=%d\n", p[0], p[3]);
    delete[] p;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::printf("usage: %s 1|2|3|4\n", argv[0]);
        return 2;
    }
    int which = std::atoi(argv[1]);
    try {
        switch (which) {
        case 1: bug1_new_array_delete(); break;
        case 2: bug2_base_delete(); break;
        case 3: bug3_leak_on_throw(); break;
        case 4: bug4_off_by_one(); break;
        default: std::puts("1|2|3|4"); return 2;
        }
    } catch (const std::exception& e) {
        std::printf("caught exception: %s\n", e.what());
    }
    std::puts("done");
    return 0;
}
