# half-close — shutdown(SHUT_WR) 与 close 的 FIN/RST 对照

配套 Day5 次条2《close 之后还能收到数据？shutdown(SHUT_WR) 与 close 的 1 个关键差别》。

## 文件

- `half_close.cpp`：同一程序 fork 客户端/服务端，跑两个场景：
  1. 服务端 `shutdown(SHUT_WR)` 后继续 `recv`，客户端看到 EOF 后仍能 `send`；
  2. 服务端确认接收队列有 4096 字节未读数据后直接 `close`，客户端 `recv` 收到 `ECONNRESET`。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror half_close.cpp -o half_close
./half_close
```

本机输出：

```text
== shutdown(SHUT_WR) ==
client recv after server FIN: n=0 (EOF, read side closed)
client send after seeing FIN: n=14
server called shutdown(SHUT_WR), read side still open
server recv after FIN: n=14 data="data-after-fin"
server recv after peer close: n=0 errno=0 (none)

== close() with unread data ==
client sent: n=4096
client recv after server close: n=-1 errno=104 (Connection reset by peer)
server closes with 4096 unread bytes in receive queue
```

## 抓包对照

```text
tcpdump -i lo -nn -S 'tcp port 9000' -w halfclose.pcap
tshark -r halfclose.pcap -Y 'tcp.flags.fin==1 || tcp.flags.reset==1'
```

`shutdown(SHUT_WR)` 只发 FIN，读方向仍可用；`close` 时若接收缓冲有未读数据，内核发 RST，不发 FIN。`FIONREAD` 用来确认数据已到接收队列，避免时序抖动。
