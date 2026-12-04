// erase_bug.cpp
// g++ -std=c++17 -g -D_GLIBCXX_DEBUG erase_bug.cpp -o erase_bug && ./erase_bug
#include <cstdio>
#include <vector>

int main() {
    std::vector<int> v{2, 4, 6, 8};

    for (auto it = v.begin(); it != v.end(); ++it) {
        if (*it % 2 == 0) {
            v.erase(it);   // it 从这里开始失效
        }
    }

    for (int x : v) std::printf("%d ", x);
    std::puts("");
    return 0;
}
