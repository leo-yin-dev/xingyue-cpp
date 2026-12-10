# select-poll：1024 位位图、第 1025 个 fd 与 poll 对照

配套 Day8 主条《select 的 1024 上限不是传说：第 1025 个连接为什么直接崩》。

## 编译

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror select_echo.cpp -o select_echo
g++ -std=c++17 -O2 -Wall -Wextra -Werror poll_echo.cpp -o poll_echo
g++ -std=c++17 -O2 -Wall -Wextra -Werror conn_bench.cpp -o conn_bench
g++ -std=c++17 -O2 -Wall -Wextra -Werror fd_limit.cpp -o fd_limit
```

ASan 版本需要关掉 glibc 的 fortify，否则会在 `FD_SET` 前先触发 `*** buffer overflow detected ***`，看不到 ASan 的栈报告：

```bash
g++ -std=c++17 -O1 -g -fsanitize=address \
    -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
    fd_limit.cpp -o fd_limit_asan
./fd_limit_asan
```

## fd_limit：第 1025 个 fd 写穿栈

`fd_limit.cpp` 只做两件事：对 fd 1023 调一次 `FD_SET`，再对 fd 1024 调一次。ASan 输出：

```text
FD_SETSIZE=1024 sizeof(fd_set)=128 bytes (1024 bits)
FD_SET(1023) ok, bit 1023 is inside the last byte
ERROR: AddressSanitizer: stack-buffer-overflow ... READ of size 8
  This frame has 1 object(s):
    [32, 160) 'set' (line 9) <== Memory access at offset 160 overflows
```

`fd_set` 是 16 个 64 位字，fd 1024 要访问下标 16，正好越过末尾 8 字节。没有 ASan 时这是未定义行为，可能不崩，也可能改坏相邻栈变量。

## conn_bench：100/500/1000 个空闲 fd 的每轮成本

```bash
./conn_bench
```

本机（4 核，Linux 5.15）2000 轮平均：

| fd 数 | select | poll | select/poll |
| --- | --- | --- | --- |
| 100 | 1.07 µs/轮 | 0.85 µs/轮 | 1.27 |
| 500 | 3.85 µs/轮 | 2.74 µs/轮 | 1.41 |
| 1000 | 7.21 µs/轮 | 4.99 µs/轮 | 1.45 |

`timeout=0`，每轮都重建 `fd_set`，测的是“没有事件时检查一遍”的纯扫描成本。

## select_echo / poll_echo：1100 条连接的差别

```bash
./select_echo 9508 > select.log 2>&1 &
./poll_echo 9509 > poll.log 2>&1 &
# 另开终端，用 Day7 的压测客户端
g++ -std=c++17 -O2 -Wall -Wextra -Werror ../blocking-server/slow_client.cpp -o slow_client
./slow_client bench --port 9508 --conns 1000 --seconds 2
./slow_client bench --port 9509 --conns 1000 --seconds 2
./slow_client bench --port 9508 --conns 1100 --seconds 1
./slow_client bench --port 9509 --conns 1100 --seconds 1
```

本机结果：

```text
select 1000 conns: BENCH connected=1000/1000 ... qps=312846
poll   1000 conns: BENCH connected=1000/1000 ... qps=326078
select 1100 conns: connected=1100/1100 errors=81 qps=296231
poll   1100 conns: connected=1100/1100 errors=0  qps=326266
```

`select_echo` 在 accept 后检查 `c >= FD_SETSIZE`，超限的 fd 直接 `close` 并打印 `REJECT`；服务端日志最终是 `STATS accepted=1019`。`poll_echo` 没有这个上限，1100 条全部接住。

## 关键点

- `fd_set` 是 1024 位的栈上位图，不是可扩容数组，`fd >= 1024` 时 `FD_SET` 越界。
- `select` 的 `nfds` 是最大 fd 加一；三组集合是输入输出参数，每轮必须重建。
- `poll` 的 `pollfd` 数组没有 1024 上限，但内核仍线性扫描，复杂度还是 O(n)。
- 两个 echo 服务器都把监听 fd 设为非阻塞，accept 循环到 `EAGAIN`，否则一次就绪只能取一个连接。
