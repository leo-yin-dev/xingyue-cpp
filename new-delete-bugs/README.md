# new/delete 找 bug：四个独立的错误示例

对应文章：《C++ 看代码找 bug：4 个 new/delete 的雷，你能一眼看出几个？》（文章链接待补）

## 文件

- `bug_hunt.cpp`：四个故意写错的 case，用命令行参数 `1` 到 `4` 分别运行，避免前一个崩溃挡住后一个。

## 编译运行

```bash
g++ -std=c++17 -g -O1 -fsanitize=address bug_hunt.cpp -o bug_hunt
./bug_hunt 1
./bug_hunt 2
./bug_hunt 3
./bug_hunt 4
```

加上 `-Wall -Wextra` 时，case 1 会触发 `-Wmismatched-new-delete` 警告；其余三个没有编译期警告。

## 四个 case 与预期报告

| 参数 | 场景 | ASan / LSan 报告 |
| --- | --- | --- |
| 1 | `new[]` 配标量 `delete` | `bad-free`，指针位于 24 字节分配块内 8 字节处（数组 cookie） |
| 2 | 基类析构非 virtual，却通过 `Base*` 执行 `delete[]` | `new-delete-type-mismatch`：分配 136 字节，按 12 字节释放 |
| 3 | `new` 之后抛异常，`delete` 走不到 | `LeakSanitizer`：133 字节泄漏（32 直接 + 101 间接） |
| 4 | 循环条件 `i <= 4` 访问 `new int[4]` | `heap-buffer-overflow`：在 16 字节区域后写 4 字节 |

报告中的地址、PID 每次运行都会变，错误类型和字节数是稳定的。

## 修复方向

1. `new[]` 必须配 `delete[]`；数组元素地址前面可能有 cookie，不能把元素地址直接交给标量 `delete`。
2. 准备通过基类指针删除派生对象时，基类析构函数必须是 `virtual`；数组删除还要保证静态类型与实际类型一致。
3. 用 `std::unique_ptr` / `std::vector` 等 RAII 容器管理资源，避免异常路径漏掉 `delete`。
4. 数组下标范围是 `[0, n)`，循环条件用 `i < n`；边界类问题用 ASan 回归。

这些示例只用于演示未定义行为，不要在生产代码中模仿。
