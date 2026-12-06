# so-reuseaddr — TIME_WAIT、SO_REUSEADDR 与 SO_REUSEPORT

配套 Day7 次条1《SO_REUSEADDR 到底解决了什么？TIME_WAIT 下 bind 失败的 60 秒》。

## 文件

- `reuseaddr.cpp`：先建立监听并接受一条连接，服务端主动关闭连接制造 TIME_WAIT，然后依次测试：不带 `SO_REUSEADDR` 的 bind、带 `SO_REUSEADDR` 的 bind、第二个监听者只带 `SO_REUSEADDR` 的 bind，以及两个都带 `SO_REUSEPORT` 的监听 socket。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror reuseaddr.cpp -o reuseaddr
./reuseaddr
```

本机输出：

```text
listen port = 42231
after server-side close, check: ss -tan state time-wait '( sport = :42231 )'
bind without SO_REUSEADDR                  rc=-1 errno=98 (Address already in use)
bind with SO_REUSEADDR                     rc=0 errno=0 (ok)
second listener, only SO_REUSEADDR         rc=-1 errno=98 (Address already in use)
SO_REUSEPORT pair on one port              first=ok second=ok port=33309
```

端口每次运行随机；先记下 `listen port` 再执行提示里的 `ss` 命令。TIME_WAIT 中的连接：

```text
Recv-Q Send-Q Local Address:Port  Peer Address:Port
0      0      127.0.0.1:42231   127.0.0.1:43486
```

## 结论

- 服务端先 `close` 已接受的连接，主动关闭方进入 TIME_WAIT，Linux 固定 60 秒（2MSL）。`net.ipv4.tcp_fin_timeout` 管的是 FIN_WAIT_2，改不了 TIME_WAIT。
- TIME_WAIT 期间该四元组不能复用；新监听 socket `bind` 同一端口返回 `EADDRINUSE`（errno 98）。
- `SO_REUSEADDR` 只允许绑定被 TIME_WAIT 占用的地址；同一时刻仍然只能有一个监听 socket，第二个监听者照样失败。
- `SO_REUSEPORT` 才允许多个活着的 socket 绑同一端口，由内核分流新连接，用于多进程/多线程 accept；所有 socket 都要设置，且属于同一用户。
- `net.ipv4.tcp_tw_reuse` 只影响主动发起连接时复用 TIME_WAIT，不能帮助监听 socket 绑定。
