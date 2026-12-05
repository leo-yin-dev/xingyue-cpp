# Day3 主条：手写 unique_ptr

对应文章：《手写 unique_ptr：RAII、移动语义、删除器 80 行完整实现》

## 编译运行

```bash
g++ -std=c++17 -Wall -Wextra -Werror -O0 unique_ptr_demo.cpp -o unique_ptr_demo
./unique_ptr_demo
```

在 Ubuntu 22.04、g++ 13.4.0、x86-64 上零警告通过，输出如下（地址与 `(nil)` 的写法随 libc 版本略有差异）：

```text
[1] sizeof 与空删除器 EBO
UniquePtr<int>                     8
UniquePtr<int, FreeDeleter>        8
UniquePtr<int, void(*)(int*)>      16
UniquePtr<int, CountDeleter>       16
UniquePtr<int, lambda(no cap)>     8
UniquePtr<int, lambda(cap int)>    16
[2] 移动：源指针置空
  ctor 1
  after move: a=(nil) b->id=1 bool(b)=1 bool(a)=0
  dtor 1
[3] 数组特化：operator[] 与 delete[]
  arr[2]=30 sizeof(arr)=8
  ctor 0
  ctor 0
  ctor 0
  dtor 0
  dtor 9
  dtor 0
[4] 自定义删除器
  CountDeleter calls=1
  lambda deleter calls=1
[5] release / reset / 异常安全
  ctor 3
  after release: r=(nil) raw->id=3
  dtor 3
  ctor 7
  dtor 7
  caught: boom
[6] 与 std::unique_ptr 对照
  std: moved-from=(nil) value=42 sizeof=8
```

## 实现要点

- `PtrStorage` 对空删除器使用私有继承触发 EBO；非空删除器退化为“指针 + 删除器”两个成员。
- `UniquePtrBase` 只保存一个 `T*`，拷贝构造/拷贝赋值 `= delete`，移动构造/移动赋值 `noexcept` 且把源指针置空。
- `UniquePtr<T[]>` 偏特化，默认删除器走 `delete[]`，并提供 `operator[]`。
- 无状态删除器、函数指针、带状态删除器、无捕获 lambda、捕获 int 的 lambda 的 `sizeof` 分别为 8、16、16、8、16，与文中表格一致。
- 构造函数抛异常时由栈展开析构 `UniquePtr`，输出中 `dtor 7` 出现在 `caught` 之前，可用于验证无泄漏。

源文件中的实现部分（到 `struct Tracked` 之前）约 85 行，非空行 75 行；文章里称“80 行左右”指这一段核心实现。
