# 移动语义：std::move 到底移走了什么

对应文章：《C++ 移动语义到底移走了什么？从 std::string 的 32 字节布局讲起》（文章链接待补）

## 文件

- `move_demo.cpp`：文章配套的完整程序，覆盖 std::move 的类型、std::string 布局与 SSO 边界、长短字符串移动、vector 指针交接、自定义类型移动、const 对象「移动」以及 vector 扩容时的拷贝/移动选择。

## 编译运行

```bash
g++ -std=c++17 -O0 -Wall -Wextra move_demo.cpp -o move_demo
./move_demo
```

## 示例说明

程序分为 8 个小节：

0. `std::move` 的返回类型：`static_assert` 验证 `decltype(std::move(string&))` 是 `string&&`。
1. 对象大小：本机 `sizeof(std::string) == 32`、`sizeof(std::vector<int>) == 24`。
2. SSO 边界：15 个字符的 string 数据在对象内部，16 个字符转到堆上（libstdc++）。
3. 长字符串 move：只交接堆指针，`long_dst.data()` 与移动前 `long_src.data()` 相同，源对象被置空。
4. 短字符串 move：SSO 数据在对象内部，无法交接指针，只能逐字节拷贝。
5. vector move：三个指针整体交接，源 vector 变为空。
6. 自定义 `Buffer`：移动构造接管指针并把源指针置为 `nullptr`。
7. `const` 对象的「move」：`std::move(const string&)` 得到 `const string&&`，实际调用拷贝构造，地址不同。
8. vector 扩容：移动构造未标 `noexcept` 的 `Widget` 扩容时输出 `copy`；标了 `noexcept` 的 `WidgetNoThrow` 输出 `move`。

## 预期输出要点

- 第 8 节分别打印 `copy` 和 `move`，这是文章「两个容易被忽略的坑」一节引用的输出。
- 所有地址值每次运行都会变化，不必与文章对照；SSO 阈值取决于标准库实现。
