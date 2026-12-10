# epoll-server：红黑树、就绪链表与 1 万空闲连接的对照

配套 Day9 主条《epoll 快不是因为“事件驱动”：红黑树、就绪链表和回调的真实分工》。

## 编译

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror epoll_echo.cpp -o epoll_echo
g++ -std=c++17 -O2 -Wall -Wextra -Werror conn_stress.cpp -o conn_stress
```

`bench.sh` 还会编译 `../select-poll/poll_echo.cpp` 作为对照组。

## bench.sh：1 万空闲 + 100 活跃连接

先把 fd 上限调大，否则 1 万连接建不起来：

```bash
ulimit -n 40000
IDLE=10000 ACTIVE=100 DURATION=5 ./bench.sh
```

本机（Ubuntu 24.04，g++ 13.3.0，Linux 6.8，4 核，回环地址）真实输出：

```text
idle=10000 active=100 duration=5s
CONNECT idle=10000 active=100 failed=0 elapsed_ms=432.9
STRESS idle=10000 active=100 seconds=5.00 completed=976565 errors=0 qps=195313 p50_us=365 p99_us=1056
STATS accepted=10100 requests=976654 bytes=62505856 cpu_user_s=0.854 cpu_sys_s=4.343 rss_kb=1988
CPU epoll: 93.9% (ticks=519, 5.53s)
CONNECT idle=10000 active=100 failed=0 elapsed_ms=186.0
STRESS idle=10000 active=100 seconds=5.00 completed=118367 errors=0 qps=23673 p50_us=3220 p99_us=7070
STATS accepted=10100 active=0
CPU poll: 99.6% (ticks=526, 5.28s)
```

epoll QPS 19.5 万、P99 1.06ms；poll QPS 2.4 万、P99 7.07ms。两者都把单核打到 94% 以上——epoll 的优势是同核吞吐，不是省 CPU。

## 关键点

- `epoll_create1` 建 `eventpoll`：红黑树管注册，就绪链表管交付，`ep_poll_callback` 在内核里搬节点。
- `epoll_wait` 只拷就绪事件，O(就绪数)；`poll` 每轮线性扫描全部 `pollfd`。
- epoll 没有 mmap，用户态与内核态之间仍然是 `epoll_wait` 时的拷贝。
- 监听 fd 与连接 fd 全部非阻塞；`accept` 循环到 `EAGAIN`；对端关闭走 `epoll_ctl(DEL) + close`。
