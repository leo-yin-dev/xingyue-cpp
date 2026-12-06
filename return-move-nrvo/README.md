# Day4 次条2：return std::move、NRVO 与 O(n²) 字符串拼接

配套文章：《这段“优化”过的字符串拼接，为什么反而慢了 3 倍？》（文章链接待补）

## 文件

- `return_move_nrvo.cpp`：对比 `return local;` 与 `return std::move(local);` 的构造/拷贝/移动计数；对比 `out += p` 与“复制累加器再 move 回来”的拼接耗时。

## 编译与运行

严格编译会故意触发 `-Wpessimizing-move`，因为文件里保留了要演示的错误写法：

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror return_move_nrvo.cpp -o return_move_nrvo
# 预期报错：moving a local object in a return statement prevents copy elision

g++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-pessimizing-move return_move_nrvo.cpp -o return_move_nrvo
./return_move_nrvo
```

环境：Ubuntu 22.04，g++ 13.4.0，libstdc++，x86-64。

## 输出要点

```text
return p (NRVO)        ctor=1 copy=0 move=0
return std::move(p)    ctor=1 copy=0 move=1

n=8    good=66 ns    bad=277 ns    ratio=4.20
n=20   good=97 ns    bad=679 ns    ratio=7.00
n=200  good=617 ns   bad=16677 ns  ratio=27.03
n=800  good=2299 ns  bad=114277 ns ratio=49.71
```

- `return std::move(p)` 阻止 NRVO，多一次移动；对长字符串这次移动很便宜，但 g++ 会直接告警。
- `join_bad` 每个迭代都复制整个累加器，复杂度从 O(n) 退化到 O(n²)；移动到后面只能省最后一份拷贝。
- 正确写法：先 `reserve` 总长度，再 `out += p`，最后 `return out;`。
