# vector.erase 之后迭代器失效

对应文章：《C++ 看代码找 bug：vector.erase 之后，这个 ++it 错在哪？》（文章链接待补）

## 文件

- `erase_bug.cpp`：遍历中调用 `v.erase(it)` 后继续 `++it` 的错误写法。

## 编译运行

普通编译（未定义行为，本机输出 `4 8`）：

```bash
g++ -std=c++17 -O2 erase_bug.cpp -o erase_plain
./erase_plain
```

Debug STL（直接 abort，并指出失效迭代器）：

```bash
g++ -std=c++17 -g -D_GLIBCXX_DEBUG erase_bug.cpp -o erase_bug
./erase_bug
```

输出以 `_GLIBCXX_DEBUG` 的 `safe_iterator.h` 报错开始，进程中止。

## 示例说明

- `erase(it)` 会让 `it` 及其后的迭代器全部失效，之后对 `it` 做 `++it` 是未定义行为。
- 普通编译下的 `4 8` 只是本机这一次运行的结果，不能依赖；换个编译器、标准库或优化级别都可能不同。
- `_GLIBCXX_DEBUG` 用 Debug 版容器把失效迭代器变成可检测的错误，这是文章里「Debug 直接 abort」的来源。
- 三种正确写法（`while + it = v.erase(it)`、erase-remove 惯用法、C++20 `std::erase_if`）见下一期文章。
