# epoll-wait-cases：超时、EINTR 与惊群的三种真相

配套 Day9 次条2《epoll_wait 返回 0 是出错了吗？超时、EINTR 和惊群的 3 种真相》。

## 编译

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread epoll_wait_cases.cpp -o cases
```

## 三个场景

```bash
./cases timeout   # timeout=0 与 timeout=200 的返回值
./cases eintr     # SIGALRM（不带 SA_RESTART）打断 epoll_wait
./cases herd --threads 4 --conns 100 --gap-ms 5
./cases herd --threads 4 --conns 100 --gap-ms 5 --exclusive
```

本机（Ubuntu 24.04，Linux 6.8，4 核）真实输出：

```text
timeout=0 rc=0 elapsed_ms=0.00
timeout=200 rc=0 elapsed_ms=219.76
round=1 rc=-1 errno=EINTR alarms=1
round=2 rc=-1 errno=EINTR alarms=2
round=3 rc=-1 errno=EINTR alarms=3
after-disable rc=0 elapsed_ms=137.59 eintr_total=3
mode=plain threads=4 conns=100 gap_ms=5
wakeups=107 accepted=100 wakeups_per_conn=1.07
per-thread wakeups: 2 11 1 93
per-thread accepts: 2 8 0 90
per-thread vcsw: 108 107 109 104
sched_wakeups_total=428 sched_wakeups_per_conn=4.28
mode=EPOLLEXCLUSIVE threads=4 conns=100 gap_ms=5
wakeups=100 accepted=100 wakeups_per_conn=1.00
per-thread wakeups: 100 0 0 0
per-thread accepts: 100 0 0 0
per-thread vcsw: 105 12 11 12
sched_wakeups_total=140 sched_wakeups_per_conn=1.40
```

## 关键点

- `epoll_wait` 返回 0 是超时，不是错误；`timeout=-1` 永久阻塞，`timeout=0` 立即返回。
- 返回 -1 且 `errno=EINTR` 是被信号打断；`epoll_wait` 从不因 `SA_RESTART` 自动重启。
- 惊群的白唤醒不体现在 `epoll_wait` 返回值里：普通模式每次连接唤醒 4.28 个线程，返回值只显示 1.07 个；每线程 `ru_nvcsw`（`getrusage(RUSAGE_THREAD)`）才能量化。
- `EPOLLEXCLUSIVE` 把唤醒压到 1.40 次/连接，但固定落在同一线程；多线程监听分流通常用 `SO_REUSEPORT`。
