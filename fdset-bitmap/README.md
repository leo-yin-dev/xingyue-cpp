# fdset-bitmap：fd_set 的位图布局与两种 select 写错

配套 Day8 次条1《fd_set 是位图不是数组：select 三个参数最常见的 2 种写错》。

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror fdset_demo.cpp -o fdset_demo
./fdset_demo
```

本机输出：

```text
sizeof(fd_set)=128 bytes; set fds 1,3,8 -> byte[0]=0x0a FD_ISSET(3)=1 FD_ISSET(4)=0
wrong nfds=2: rc=0; nfds=6: rc=1 FD_ISSET=1 (data was ready)
timeout first=0; reuse stale set=0; rebuild set=1 FD_ISSET=1
```

## 三段各自在证明什么

1. `show_bitmap`：fd 1、3、8 置位后，`fd_set` 的第一个字节是 `0x0a`（bit 1 和 bit 3），说明它是位图而不是“每个 fd 一个元素”的数组。
2. `wrong_nfds`：`socketpair` 的 `sv[1]` 是 5，数据已经写好。`select(2, ...)` 只检查 fd 0/1，返回 0；改成 `sv[1] + 1` 后返回 1。
3. `stale_set`：第一次超时后 `rfds` 被内核清零，直接复用仍然返回 0；重新 `FD_ZERO`/`FD_SET` 后返回 1。

## 手动改一改

- 把 `select(2, ...)` 改成 `select(sv[1] + 1, ...)`，第一段立刻从 `rc=0` 变成 `rc=1`。
- 删掉第二次 `select` 前的 `FD_ZERO`/`FD_SET`，第三段从 `rebuild set=1` 变回 0。

## 结论

- `nfds = max fd + 1`，不是连接数。
- `readfds` 是输入输出参数，返回后只剩就绪位；循环里必须每轮重建。
- `rc == 0` 是超时，`rc < 0` 且 `errno == EINTR` 是被信号打断，都不是故障。
