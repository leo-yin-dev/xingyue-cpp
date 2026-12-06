# Day4 次条1：std::move 之后的 moved-from 状态

配套文章：《std::move 之后对象还能用吗？一个被忽略的标准细节》（文章链接待补）

## 文件

- `moved_from_state.cpp`：实测 `std::string`、`std::vector`、`unique_ptr`、`shared_ptr`、`optional` 和自定义 `Box` 的 moved-from 状态；附带 SSO 与堆字符串的 move/copy 耗时对比。

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror moved_from_state.cpp -o moved_from_state
./moved_from_state
```

环境：Ubuntu 22.04，g++ 13.4.0，libstdc++，x86-64。

## 输出要点

```text
string(SSO)  : t=hello s.size=0 s.empty=1
string(heap) : big2.size=64 big.size=0
vector       : w.size=3 v.size=0 v.empty=1
unique_ptr   : q=7 p==nullptr=1
shared_ptr   : sq.use_count=1 sp==nullptr=1
optional     : o.has_value=1 o->size=0 o2->size=3

SSO  15B: move=16.8 ns copy=13.1 ns ratio=1.29
heap 4KB: move=4.6 ns copy=68.8 ns ratio=0.07
```

- `string`/`vector` 的 moved-from 状态是 valid but unspecified；当前 libstdc++ 通常清空，但标准不保证。
- `unique_ptr`/`shared_ptr` 的源对象保证为空；`optional` 仍 engaged，里面装的值才是 moved-from。
- 性能测试是两次赋值的 ping-pong 循环，数字随机器波动；结论是 SSO 短字符串 move 不比 copy 快，4KB 堆字符串 move 约快 15 倍。
