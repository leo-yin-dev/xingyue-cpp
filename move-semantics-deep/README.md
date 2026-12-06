# Day4 主条：C++ 移动语义——右值引用、Rule of Five、noexcept 与完美转发

配套文章：《C++ 移动语义：右值引用、std::move、完美转发到底怎么用》（文章链接待补）

## 文件

- `move_semantics_demo.cpp`：单文件示例，覆盖引用折叠、Rule of Five、`noexcept` 与 vector 扩容、完美转发的成功与失败案例。

## 编译与运行

```bash
g++ -std=c++17 -O0 -Wall -Wextra -Werror move_semantics_demo.cpp -o move_semantics_demo
./move_semantics_demo
```

环境：Ubuntu 22.04，g++ 13.4.0，libstdc++，x86-64。

## 输出要点

```text
LRef&  = int&   LRef&& = int&   RRef&  = int&   RRef&& = int&&
deduce(x)  -> ... [with T = int&]
deduce(7)  -> ... [with T = int]

Buffer      (move noexcept): copy_ctor=0 move_ctor=7 copy_assign=0 move_assign=0
SlowBuffer  (move not noexcept): copy_ctor=7 move_ctor=0 copy_assign=0 move_assign=0
```

- `Buffer` 的移动构造标了 `noexcept`，vector 从容量 1 扩到 8 时走 7 次移动。
- `SlowBuffer` 只差一个 `noexcept`，7 次扩容全部退回拷贝，因为 `std::move_if_noexcept` 要满足强异常安全。
- 完美转发部分：`relay_bad` 漏掉 `std::forward`，右值被当成左值；`relay_steal` 误用 `std::move`，传入的左值 `victim` 被搬空，size 从 13 变成 0。
