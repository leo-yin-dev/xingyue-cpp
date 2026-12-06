# recv-semantics — recv 的四种返回值

配套 Day6 次条1《recv 返回 0 不是没数据：一个 0 字节 read 背后的 3 种结局》。

## 文件

- `recv_cases.cpp`：同一程序用 fork 起真实 TCP 客户端，覆盖 `recv > 0`、`recv == 0`（对端 FIN）、`EAGAIN`（非阻塞无数据）、`EINTR`（信号打断）四种返回。
- `EINTR` 场景用 `sigaction` 注册 `SIGALRM` 且不设 `SA_RESTART`，1 秒后信号到达，阻塞中的 `recv` 返回 -1/`EINTR`。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror recv_cases.cpp -o recv_cases
./recv_cases
```

本机输出：

```text
recv > 0 : n=5 data="hello" errno=0
recv == 0: n=0 errno=0 (peer sent FIN)
recv EAGAIN: n=-1 errno=11 (Resource temporarily unavailable)
recv EINTR: n=-1 errno=4 (Interrupted system call) elapsed=1000ms alarm=1
```

## strace 对照

```text
strace -f -e trace=recvfrom ./recv_cases
```

本机关键行：

```text
recvfrom(5, "hello", 64, 0, NULL, NULL) = 5
recvfrom(5, "", 64, 0, NULL, NULL)      = 0
recvfrom(5, 0x7ffd91084d60, 64, 0, NULL, NULL) = -1 EAGAIN (Resource temporarily unavailable)
recvfrom(5, 0x7ffd91084d60, 64, 0, NULL, NULL) = ? ERESTARTSYS (To be restarted if SA_RESTART is set)
--- SIGALRM {si_signo=SIGALRM, si_code=SI_KERNEL} ---
```

`ERESTARTSYS` 是内核内部的“被信号打断”标记；没有 `SA_RESTART` 时，glibc 把它转换成用户态看到的 `EINTR`，程序里打印的 `errno=4` 就是它。

## 结论

- `recv == 0` 只表示对端有序关闭（收到 FIN），不是“暂时没数据”。
- `EAGAIN/EWOULDBLOCK` 才是非阻塞模式下“现在没数据”。
- 阻塞 `recv` 被信号打断会返回 `EINTR`，错误处理循环里必须单独判断，不能直接当成连接错误关闭。
