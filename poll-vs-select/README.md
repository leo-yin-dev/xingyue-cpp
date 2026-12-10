# poll-vs-select：同一组空闲 fd 的扫描成本

配套 Day8 次条2《poll 比 select 强在哪？把 1000 个 fd 的扫描摊开算一遍》。

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror poll_scan.cpp -o poll_scan
./poll_scan 2000
```

程序创建 100/500/1000 个空闲 `eventfd`，分别用 `select` 和 `poll` 跑指定轮数，`timeout=0`，每轮重建 `fd_set`。本机（4 核，Linux 5.15）输出：

```text
idle eventfds, timeout=0, 2000 rounds
n=100  select=   1.10 us/round ( 11.0 ns/fd)  poll=   0.85 us/round (  8.5 ns/fd)
n=500  select=   3.91 us/round (  7.8 ns/fd)  poll=   2.72 us/round (  5.4 ns/fd)
n=1000 select=   8.15 us/round (  8.1 ns/fd)  poll=   5.17 us/round (  5.2 ns/fd)
```

## 怎么读这组数

- 两边都随 fd 数线性增长：select 和 poll 都是 O(n)，没有谁“只处理活跃 fd”。
- 1000 个 fd 时 poll 每轮约 5.17µs，select 约 8.15µs；poll 省下的是位图重建、`FD_ISSET` 遍历和内核侧的位图转换。
- n=100 时差距只有 0.25µs，因为 poll 要拷贝 800 字节的 `pollfd` 数组，select 只拷 128 字节位图；fd 越多，poll 的“每 fd 8 字节”拷贝成本也线性上涨。

## 结论

`poll` 解决的是 1024 上限和“每轮重建集合”，没有解决线性扫描。连接数上万、活跃比例很低时，需要 epoll 的就绪链表，而不是继续调 poll 的参数。
