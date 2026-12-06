# tcp-lifecycle — TCP 全连接队列与 connect/accept 错位

配套 Day5 主条《为什么 connect 成功了，服务端却像没收到？TCP 全连接队列与 3 次握手的错位》。

## 文件

- `tcp_state.cpp`：一条命令复现。服务端 `listen(fd, 1)`，fork 20 个客户端并发非阻塞 connect，800ms 后只 accept `backlog+1` 条，打印每次 `tcpi_state`、客户端 connect 成功数、`ListenOverflows` 前后差值。
- `burst_client.cpp`：对任意监听端口发起 N 路并发 connect，打印成功数以及结束时 `ESTABLISHED`/`SYN_SENT` 数量。

## 编译

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror tcp_state.cpp -o tcp_state
g++ -std=c++17 -O2 -Wall -Wextra -Werror burst_client.cpp -o burst_client
```

## 运行

```text
./tcp_state
```

本机一次输出（端口每次不同）：

```text
somaxconn=4096 tcp_syncookies=1 backlog=1 port=xxxxx
server listen fd state: LISTEN
accept #1 state=ESTABLISHED
accept #2 state=ESTABLISHED
clients connect() ok: 20/20 (done state ESTABLISHED=20 SYN_SENT=0)
server accepted: 2
ListenOverflows delta: 108
ListenDrops delta: 108
```

`connect_ok` 和 `ListenOverflows` 会随 SYN 重传时序波动（实测 connect_ok 8–20，Overflows 74–110），`server accepted` 稳定为 2。关键结论是 accepted 远小于 connect 成功数。

`burst_client` 用法：

```text
./burst_client 127.0.0.1 9000 20
```

退出码 0 表示 20 路全部 connect 成功；有失败时返回 1。它只负责发起连接，需要你自己准备一个 backlog 较小、延迟 accept 的监听端。

## 观察

```text
ss -lnt
nstat -az TcpExtListenOverflows TcpExtListenDrops
sysctl net.core.somaxconn net.ipv4.tcp_max_syn_backlog net.ipv4.tcp_abort_on_overflow
```

LISTEN 状态下 `Recv-Q` 是 accept 队列当前长度，`Send-Q` 是 backlog 上限。
