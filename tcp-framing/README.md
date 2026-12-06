# tcp-framing — 12 字节协议头与流式解码器

配套 Day6 主条《TCP 根本不认识“消息”：一个 4 字节长度头如何终结粘包与半包》。

## 文件

- `protocol.hpp`：协议常量（magic=`0x5859`、version=1、12 字节头、payload 上限 1MB）、`encode()` 与流式 `Decoder` 接口。
- `protocol.cpp`：CRC32（多项式 `0xEDB88320`）与按大端逐字段编码；Decoder 先等满 12 字节头，校验 magic/version/length，再等满 payload。一次 `feed()` 可以吐出多条消息，CRC 错只丢当前帧并继续找下一帧。
- `framing_test.cpp`：1000 条 12–998 字节消息，分别走单次 feed、逐字节 feed、随机分片、真实 TCP 逐字节发送、真实 TCP 合并发送，并覆盖半包和 CRC 损坏。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror protocol.cpp framing_test.cpp -o framing_test
./framing_test
```

本机输出：

```text
messages=1000 payload=12..998 bytes=505770
single-shot : decoded=1000 crc_failures=0 protocol_error=0
one-byte    : decoded=1000 crc_failures=0 throughput=112.99 MB/s
random-chunks: decoded=1000 crc_failures=0
tcp 1-byte  : decoded=1000 crc_failures=0
tcp merged  : decoded=1000 crc_failures=0
partial     : first=3 buffered_after_first=50 then=1 total=4
corrupt     : decoded=1 crc_failures=1
```

`one-byte` 的吞吐是 50 万字节全部逐字节喂给解码器的结果（单核约 113 MB/s），衡量的是解码器状态机的开销，不是网络吞吐。

## 协议格式

| offset | size | field | 说明 |
| --- | --- | --- | --- |
| 0 | 2 | magic | `0x5859`（'X' 'Y'），大端 |
| 2 | 1 | version | 当前为 1 |
| 3 | 1 | type | 上层消息类型 |
| 4 | 4 | length | payload 字节数，大端，上限 1MB |
| 8 | 4 | crc32 | payload 的 CRC32，大端 |

头里不包含 payload 本身。解码器对 `length > 1MB` 直接判协议错误，避免对端一个长度字段把内存打爆。

## 观察

- `partial` 一行：前 3 条完整消息解出后，缓冲区还剩 50 字节（第 4 条的头 + 部分 payload），补完剩余字节后总数正好 4。
- `corrupt`：篡改第 1 条 payload 的 1 个字节，第 1 条被跳过、第 2 条解出，CRC 失败 1 次，解码器没有卡死。
- 真实 TCP 两组用 fork 起客户端，分别按 1 字节和整包发送，服务端只做 `recv + feed`，结果都是 1000 条、0 错误。
