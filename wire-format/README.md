# wire-format — struct 对齐、字节序与线上格式

配套 Day6 次条2《协议头多写 4 个字节，为什么抓包对不上？struct 对齐与网络字节序的连环坑》。

## 文件

- `wire_format.cpp`：对比 `struct Header { uint16_t magic; uint32_t length; uint16_t crc; }` 的内存布局（12 字节）与线上格式（8 字节），打印 `sizeof`、`offsetof`、序列化前后的 hex，并演示直接 `send()` 结构体、`#pragma pack(1)`、`double` 字节序三个坑。
- 所有布局假设都用 `static_assert` 锁死；换平台或改字段时编译期就会报错，而不是上线后抓包才发现错位。

## 编译与运行

```text
g++ -std=c++17 -O2 -Wall -Wextra -Werror wire_format.cpp -o wire_format
./wire_format
```

本机输出（x86-64，小端）：

```text
sizeof(Header)      = 12 (fields sum to 8)
sizeof(PackedHeader)= 8
offsetof Header     : magic=0 length=4 crc=8
offsetof Packed     : magic=0 length=2 crc=6

[1] Header in memory (x86-64, little-endian)
struct memory       : 59 58 00 00 00 10 00 00 ef be 00 00  (12 bytes)

[2] serialize field by field
wire bytes          : 58 59 00 00 10 00 be ef  (8 bytes)
peer parse(wire)    : magic=0x5859 length=4096 crc=0xbeef

[3] send() the struct directly, peer reads an 8-byte header
first 8 bytes       : 59 58 00 00 00 10 00 00  (8 bytes)
peer parse(raw)     : magic=0x5958 length=16 crc=0x0000
leftover bytes      : ef be 00 00  (4 bytes)

[4] #pragma pack(1): size is right, byte order is still wrong
packed memory       : 59 58 00 10 00 00 ef be  (8 bytes)
peer parse(packed)  : magic=0x5958 length=1048576 crc=0xefbe

[5] htonl has no double overload
double host bytes   : 1f 85 eb 51 b8 1e 09 40  (8 bytes)
double wire bytes   : 40 09 1e b8 51 eb 85 1f  (8 bytes)
```

## 三个坑

1. **填充**：`magic` 后补 2 字节、`crc` 后补 2 字节，`sizeof` 从 8 变成 12。直接 `send(fd, &h, sizeof(h))` 多发 4 字节，对端会把它们当成下一帧的开头。
2. **字节序**：`#pragma pack(1)` 只消除填充。内存里多字节整数仍按主机字节序排列，x86 上是小端；对端按大端解析，`magic`、`length`、`crc` 全错。
3. **类型**：`htonl/htons` 只接受 16/32 位整数，`double` 没有重载。要发浮点，先 `memcpy` 到 `uint64_t`，再 `htobe64`，接收端反向还原。

## 正确做法

按字段逐个序列化：每个整数先 `htons/htonl`，再 `memcpy` 到固定偏移；接收端按同样偏移 `memcpy` 出来再 `ntohs/ntohl`。不要 `reinterpret_cast` 整个结构体，也不要依赖 `#pragma pack` 的布局。
