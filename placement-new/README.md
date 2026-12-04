# placement new：在已有内存上构造，必须手动析构

对应文章：《placement new：在别人的内存上构造对象，为什么必须手写析构？》（文章链接待补）

## 文件

- `placement_new_demo.cpp`：在栈上的 `alignas` 字节数组里 placement new，演示必须手动析构、`Resource` 的析构计数，以及 vector `emplace_back` 与 `resize + 赋值` 的构造/赋值次数对比。
- `placement_delete_wrong.cpp`：反面示例，对 placement new 出来的指针执行 `delete p`，运行到 glibc 的 `free` 时 abort。

## 编译运行

```bash
g++ -std=c++17 -O0 -Wall -Wextra placement_new_demo.cpp -o placement_new_demo
./placement_new_demo
```

```bash
g++ -std=c++17 -O0 -Wall -Wextra placement_delete_wrong.cpp -o placement_delete_wrong
./placement_delete_wrong
```

## 示例说明

`placement_new_demo.cpp` 分 3 节：

1. `alignas(Config) unsigned char buf[sizeof(Config)]` 上构造 `Config`，打印 `buf`、`p` 地址，确认 `p` 落在 `buf` 内；再手动 `p->~Config()`。
2. `Resource` 在析构里 `delete[] data`。不调用析构时 `live` 保持 1；补一次 `r->~Resource()` 后 `live` 归 0。
3. 构造/赋值计数：`emplace_back` 为 `ctor=3 assign=0 dtor=0`；`resize(3)` 后逐元素赋值是 `ctor=6 assign=3 dtor=3`。

`placement_delete_wrong.cpp` 预期结果：

- 编译时 g++ 给出 `-Wfree-nonheap-object` 警告。
- 运行时先打印构造日志和地址；`delete p` 先调用 `[Payload dtor]`，随后输出 `munmap_chunk(): invalid pointer`，进程以 SIGABRT（退出码 134）结束。
- 不同 glibc 版本的报错文字可能不同，但都会 abort。

## 注意

`delete p` 只对“由普通 new 表达式返回、且类型匹配”的指针合法。placement new 的对象必须手动析构，内存由提供者按原方式回收。
