# new/delete 调用链：operator new、malloc 与数组 cookie

对应文章：《new 到底做了什么：operator new、malloc、delete[] 的完整调用链》（文章链接待补）

## 文件

- `new_delete_demo.cpp`：替换全局 `operator new/delete/new[]/delete[]`，统计分配次数与字节数，覆盖 `new` 的两步语义、`malloc_usable_size`、`nothrow`、`new_handler` 以及 `new[]` 的数组 cookie。
- `default_new_malloc.cpp`：不替换 `operator new`，单独验证 libstdc++ 默认 `new` 的底层分配来自 `malloc`。

## 编译运行

```bash
g++ -std=c++17 -O0 -Wall -Wextra new_delete_demo.cpp -o new_delete_demo
./new_delete_demo
```

```bash
g++ -std=c++17 -O0 -Wall -Wextra default_new_malloc.cpp -o default_new_malloc
./default_new_malloc
```

## 示例说明

程序分为 6 个小节：

1. `new T` 的两步：`operator new` 分配、`Widget` 构造；`delete` 时先析构、再 `operator delete`。同一段逻辑还用手写的 `operator new + placement new + 显式析构 + operator delete` 展开了一遍。
2. `malloc_usable_size(new int)` 在本机返回 24，说明拿到的是 glibc 的 malloc chunk。`new_delete_demo.cpp` 里看的是自定义 `operator new` 的块；`default_new_malloc.cpp` 不替换 `operator new`，验证默认实现同样返回 24。
3. `nothrow`：小对象分配成功返回非空指针；64 TiB 的请求失败返回 `nullptr`。
4. `new_handler`：`malloc` 失败后调用 handler；handler 抛 `bad_alloc`，被 `catch` 捕获。
5. `new[]` 的 cookie：`Tracked[5]` 的 `operator new[]` 收到 28 字节（`5 * 4 + 8`），`cookie[-1] == 5`，`delete[]` 调用 5 次析构；平凡析构的 `Plain[5]` 只收到 20 字节，没有 cookie。
6. 总账：`operator new` 4 次 16 字节，`operator new[]` 2 次 48 字节。

## 预期输出要点

- `delete w` 的输出里，`Widget::~Widget()` 在 `operator delete` 之前；C++14 起可能调用带 size 的 `operator delete`，日志里显示为 `(sized)`。
- cookie 的读取（`reinterpret_cast<std::size_t*>(arr)[-1]`）只是观察 Itanium ABI / GCC 的实现，不是标准 C++，生产代码不要依赖。
- `malloc_usable_size` 只对 malloc 家族返回的指针有效，属于 glibc 扩展。
