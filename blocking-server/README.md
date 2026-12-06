# blocking-server — 单线程与 thread-per-connection 的阻塞 echo

配套 Day7 主条《1 个客户端不读数据，为什么整个服务器都卡住？阻塞 socket 的 C10K 死局》。

## 文件

- `blocking_echo.cpp`：阻塞 echo 服务器，`--mode single` 在 accept 循环里直接处理连接，`--mode thread` 每个连接起一个 detached 线程；`--sndbuf N` 设置 `SO_SNDBUF`。退出时打印 accepted、requests、QPS、峰值工作线程、RSS、VmSize 和进程级上下文切换次数。
- `slow_client.cpp`：`slow` 模式先发 256KB 再停读 3 秒，同时用第二个连接测 ping 延迟；`bench` 模式用非阻塞 socket + `poll` 压测，每条连接同时只有一个 64B 请求在途。
- `bench.sh`：依次用 1/10/100/1000 条连接跑 2 秒，输出客户端 QPS 与服务端 STATS。

## 编译

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror blocking_echo.cpp -o blocking_echo
g++ -std=c++17 -O2 -Wall -Wextra -Werror slow_client.cpp -o slow_client
```

## 慢客户端实验

终端 1，单线程模式，发送缓冲压到 4KB：

```text
./blocking_echo --port 9101 --mode single --sndbuf 4096
```

终端 2：

```text
./slow_client slow --port 9101 --bytes 262144 --sleep-ms 3000
```

本机输出（single）：

```text
A sent 262144/262144 bytes in 0 ms, then stops reading
A drained 262144/262144 bytes after 3001 ms sleep (t=3001 ms)
B ping echoed after 2502 ms (n=4)
```

把服务端换成 `--mode thread` 再跑一次：

```text
A sent 262144/262144 bytes in 0 ms, then stops reading
B ping echoed after 0 ms (n=4)
A drained 262144/262144 bytes after 3001 ms sleep (t=3001 ms)
```

A 的 `send` 在两种模式下都会阻塞约 3 秒，区别是单线程模式把整个 accept 循环一起拖住，B 的 ping 排了 2502ms；线程模式下 B 有独立线程，0ms 返回。

## 压测

```text
./bench.sh
```

本机（4 核，回环，2 秒）结果：

```text
conns=1:    QPS 85,720;  peak_active=1;    RSS 2,172 KB;  Vm 80,324 KB;   voluntary_ctxt 171,406
conns=10:   QPS 208,834; peak_active=10;   RSS 2,240 KB;  Vm 563,664 KB;  voluntary_ctxt 416,950
conns=100:  QPS 216,233; peak_active=100;  RSS 5,032 KB;  Vm 1,014,604 KB; voluntary_ctxt 432,891
conns=1000: QPS 156,088; peak_active=1000; RSS 20,724 KB; Vm 8,383,204 KB; voluntary_ctxt 317,847
```

`STATS` 里的 `threads` 是进程退出瞬间的线程数：100/1000 连接时工作线程已经陆续退出，所以显示 96/995；峰值要看 `peak_active`。`VmSize` 每线程约 8MB 栈，1000 线程正好约 8GB 虚拟内存，RSS 只有 20MB，因为栈页大多没被触碰。

## 结论与边界

- `send` 阻塞会占住整个单线程服务器；thread-per-connection 只是把阻塞隔离到单个连接。
- 线程数随连接数线性增长，1000 连接已到 8GB 虚拟内存；连接数再大，`pthread_create` 会先失败。
- 压测客户端和服务端在同一台机器上，客户端自身也要 `poll` 1000 个 fd，QPS 会受客户端影响；数字用于看趋势，不是绝对性能上限。
