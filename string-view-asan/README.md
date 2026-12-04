# string_view 悬垂指针：ASan 实录

对应文章：《C++ string_view 不是零拷贝：一次 ASan 抓到的悬垂指针》（文章链接待补）

## 文件

- `string_view_dangling.cpp`：有 bug 的版本。`get_host()` 返回指向局部 `std::string` 堆缓冲区的 `string_view`，函数返回后缓冲区已释放，读取时触发 `heap-use-after-free`。
- `string_view_fixed.cpp`：两种正确写法。`string_view` 只作为函数参数，调用期间 owner 一定活着；需要返回时返回拥有所有权的 `std::string`。

## 编译运行

有 bug 的版本（预期被 AddressSanitizer 拦截）：

```bash
g++ -std=c++17 -g -fsanitize=address string_view_dangling.cpp -o sv_bad
./sv_bad
```

输出以 `ERROR: AddressSanitizer: heap-use-after-free` 开头，进程以非零状态退出。这是预期结果，不是编译或运行环境问题。

修复版本：

```bash
g++ -std=c++17 -g -fsanitize=address string_view_fixed.cpp -o sv_good
./sv_good
```

输出两行 `host=db01`，ASan 无报错。

## 示例说明

- `string_view` 只保存指针和长度，不拥有字符，也不保证以 `'\0'` 结尾；打印时应把长度一起传给 `printf`（`%.*s`）。
- 判断 `string_view` 是否安全，先看 owner 的生命周期：视图不能比它指向的内存活得更久。
- 三种修法对应文章第 3 节：返回 `std::string`；`string_view` 只做函数参数；必须存下来时存 `std::string`。
- ASan 报错中的地址和行号每次运行可能不同，行号对应本目录源文件。
