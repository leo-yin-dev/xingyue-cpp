# epoll-et-drain：ET 模式只读一次的丢数据现场

配套 Day9 次条1《epoll ET 模式少一次唤醒，为什么你的服务器却卡死了？》。

## 编译

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror et_bug.cpp -o et_bug
g++ -std=c++17 -O2 -Wall -Wextra -Werror et_fixed.cpp -o et_fixed
g++ -std=c++17 -O2 -Wall -Wextra -Werror et_client.cpp -o et_client
```

## 复现三个模式

`et_bug` 每次事件只 `recv` 1024 字节；`--lt` 切水平触发，默认是边沿触发。`et_fixed` 是 ET 的正确写法：非阻塞 + 循环读到 `EAGAIN`。

```bash
# LT：同一份“只读一次”的代码，靠 LT 重新通知把数据读完
./et_bug --port 9711 --lt &   sleep 0.3
./et_client --port 9711 --bytes 1048576 --wait-ms 1500
kill %1

# ET-bug：只回 3072 字节，随后停住
./et_bug --port 9712 &        sleep 0.3
./et_client --port 9712 --bytes 1048576 --wait-ms 1500
ss -tin | grep 9712
kill -TERM %1

# ET-fixed：读到 EAGAIN，1MB 完整回显
./et_fixed --port 9713 &      sleep 0.3
./et_client --port 9713 --bytes 1048576 --wait-ms 1500
kill -TERM %1
```

本机（Ubuntu 24.04，Linux 6.8，回环地址）真实输出：

```text
LT:       CLIENT sent=1048576 echoed=1048576 reads=40 elapsed_ms=106.1 status=complete
          STATS accepted=1 reads=1033 bytes_out=1048576
ET-bug:   CLIENT sent=1048576 echoed=3072 reads=2 elapsed_ms=1813.2 status=stalled
          STATS accepted=1 reads=3 bytes_out=3072
ET-fixed: CLIENT sent=1048576 echoed=1048576 reads=18 elapsed_ms=0.7 status=complete
          STATS accepted=1 reads=16 bytes_out=1048576
```

ET-bug 阻塞期间的 `ss -tin`：

```text
ESTAB 124096 0    127.0.0.1:9712   127.0.0.1:46856   <- 服务端 Recv-Q 124096
ESTAB 0 921408    127.0.0.1:46856  127.0.0.1:9712    <- 客户端 Send-Q 921408
```

124096 + 921408 = 1045504，正好是 1MB 减去已回显的 3072 字节。

## 关键点

- ET 不是“只触发一次”，是“只在状态变化时触发”；对端停止发送后，缓冲区里没读完的数据不会再触发新事件。
- ET 的三条铁律：fd 非阻塞、循环 `recv` 到 `EAGAIN`、`recv==0` 走关闭。
- 定位手段：`ss -tin` 看 Recv-Q 残留，`strace -c -e trace=recvfrom` 对比 `recv` 次数。
