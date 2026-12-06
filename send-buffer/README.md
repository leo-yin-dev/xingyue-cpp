# send-buffer — send 成功只代表拷进内核缓冲

配套 Day7 次条2《send 返回成功，数据就一定发出去了吗？8KB 发送缓冲区的“假成功”》。

## 文件

- `send_buffer.cpp`：父进程监听随机端口并 `fork` 出慢读客户端。客户端连上后 2 秒不读，之后每 64KB 停 30ms；服务端把 `SO_SNDBUF` 请求为 4096，按 4KB 一块循环发送 1MB，每次打印 `send` 返回值、`TIOCOUTQ` 队列长度和耗时。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror send_buffer.cpp -o send_buffer
./send_buffer
```

本机输出：

```text
client: connected, not reading for 2000 ms
server: SO_SNDBUF requested=4096 actual=8192
server: send #1 n=4096 queued=0->0 cost=0.0 ms total=4096
server: send #2 n=4096 queued=0->0 cost=0.0 ms total=8192
server: send #3 n=4096 queued=0->0 cost=0.0 ms total=12288
server: send #4 n=4096 queued=0->0 cost=0.0 ms total=16384
server: send #5 n=4096 queued=0->0 cost=0.0 ms total=20480
server: send #6 n=4096 queued=0->0 cost=0.0 ms total=24576
server: send #7 n=4096 queued=0->0 cost=0.0 ms total=28672
server: send #8 n=4096 queued=0->0 cost=0.0 ms total=32768
server: send #27 n=4096 queued=36864->0 cost=1959.8 ms total=110592
server: send blocked for 1960 ms (slow client not reading)
client: received 1048576 bytes in 482 ms
server: queued_final=49152 total=1048576 elapsed=2050 ms
```

## 结论

- `send` 返回的是本次拷进内核发送缓冲的字节数，不是对端应用收到的字节数。
- `SO_SNDBUF` 请求 4096，Linux 实际给 8192（内核按两倍计算）；它只是发送缓冲上限，不是一次发送上限。
- 前 26 次 `send` 瞬间返回，是因为数据分散在服务端发送缓冲、在途链路和对端内核接收缓冲；客户端应用不读，但对端内核仍会 ACK，直到接收窗口为 0。
- 第 27 次 `send` 阻塞 1960ms，直到客户端开始读、ACK 腾出空间才返回；1MB 总耗时 2050ms，客户端真正读只用了 482ms。
- `TIOCOUTQ` 读取的是尚未被对端 ACK 的字节数；`send` 成功后它仍可能大于 0。
- `TCP_NODELAY` 只影响小包合并，不解决接收窗口为 0；可靠交付要靠应用层 ACK。
