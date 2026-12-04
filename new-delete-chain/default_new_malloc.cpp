// default_new_malloc.cpp
// g++ -std=c++17 -O0 -Wall -Wextra default_new_malloc.cpp -o default_new_malloc && ./default_new_malloc
//
// 这个程序不替换 operator new，用来观察 libstdc++ 默认 new 的底层分配。
#include <cstdio>
#include <malloc.h>

int main() {
    int* p = new int(7);
    std::printf("sizeof(int)=%zu  malloc_usable_size(new int)=%zu\n",
                sizeof(int), malloc_usable_size(p));
    delete p;
    return 0;
}
