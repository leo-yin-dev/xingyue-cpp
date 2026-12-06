# tcp-backlog — backlog 四组对照实验

配套 Day5 次条1《listen(fd, 128) 不是“最多 128 个连接”：backlog 满了，内核先丢 ACK 还是发 RST？》。

## 文件

- `backlog_probe.cpp`：对 `backlog = 0/1/5/128` 各跑一轮，每轮 50 个客户端并发 connect，服务端 500ms 后一次性排空 accept 队列，统计 connect 成功数、accepted、`ListenOverflows` 增量。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror backlog_probe.cpp -o backlog_probe
./backlog_probe
```

本机输出：

```text
somaxconn=4096, clients per case=50
backlog  connect_ok accepted   ListenOverflows+
0        28         1          201
1        50         2          140
5        37         6          178
128      50         50         0
```

`accepted` 稳定为 1/2/6/50，对应 Linux 的 `backlog+1` 和 `min(backlog, somaxconn)`；`connect_ok` 会波动，原因是被丢的 SYN 能否在超时前重传成功。

## 观察与调参

```text
ss -lnt
nstat -az TcpExtListenOverflows TcpExtListenDrops
sysctl net.core.somaxconn
sysctl net.ipv4.tcp_max_syn_backlog
sysctl net.ipv4.tcp_abort_on_overflow
```

默认 `tcp_abort_on_overflow=0`：队列满时丢最终 ACK，客户端仍可能看到 connect 成功。设为 1 后改为回 RST。修改 sysctl 需要 root，容器内可能受权限限制。
