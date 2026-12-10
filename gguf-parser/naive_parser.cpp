// naive_parser.cpp — 故意不设防的解析器，用于演示坏文件如何让它崩溃
// 编译: g++ -std=c++17 -g -fsanitize=address,undefined naive_parser.cpp -o naive_parser
// 运行: ./naive_parser [正常或损坏的] model.gguf
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s model.gguf\n", argv[0]); return 2; }
    const int fd = open(argv[1], O_RDONLY);
    struct stat st{};
    fstat(fd, &st);
    const size_t fsize = static_cast<size_t>(st.st_size);
    const uint8_t* base = static_cast<const uint8_t*>(mmap(nullptr, fsize, PROT_READ, MAP_PRIVATE, fd, 0));

    size_t pos = 0;
    auto rd = [&](auto& v) { std::memcpy(&v, base + pos, sizeof(v)); pos += sizeof(v); };

    uint32_t magic = 0;
    rd(magic);  // 读了，但不校验

    uint32_t version = 0;
    rd(version);
    uint64_t tensor_count = 0, kv_count = 0;
    rd(tensor_count);
    rd(kv_count);

    // 元数据：字符串长度直接用，不查上限
    for (uint64_t i = 0; i < kv_count; ++i) {
        uint64_t len = 0;
        rd(len);
        std::string key(reinterpret_cast<const char*>(base + pos), len);  // 长度坏掉这里就爆
        pos += len;
        uint32_t type = 0;
        rd(type);
        switch (type) {
            case 0: case 1: case 7: pos += 1; break;
            case 2: case 3: pos += 2; break;
            case 4: case 5: case 6: pos += 4; break;
            case 10: case 11: case 12: pos += 8; break;
            case 8: {
                uint64_t n = 0;
                rd(n);
                pos += n;
                break;
            }
            case 9: {
                uint32_t et = 0;
                uint64_t n = 0;
                rd(et);
                rd(n);
                if (et == 8) {
                    for (uint64_t k = 0; k < n; ++k) {
                        uint64_t l = 0;
                        rd(l);
                        pos += l;
                    }
                } else {
                    pos += n * 4;  // 假装元素都是 4 字节
                }
                break;
            }
        }
    }

    struct Entry { uint64_t offset; };
    std::vector<Entry> tensors;
    for (uint64_t i = 0; i < tensor_count; ++i) {  // count 坏掉这里就爆
        uint64_t nlen = 0;
        rd(nlen);
        pos += nlen;
        uint32_t nd = 0;
        rd(nd);
        pos += 8ull * nd;
        uint32_t type = 0;
        rd(type);
        uint64_t off = 0;
        rd(off);
        tensors.push_back({off});
    }

    const size_t data_start = (pos + 31) / 32 * 32;
    uint64_t checksum = 0;
    for (const Entry& t : tensors) {
        checksum += base[data_start + t.offset];  // 无边界检查：offset 坏掉这里就爆
    }
    std::printf("naive parse \"ok\": %zu tensors, checksum %" PRIu64 "\n", tensors.size(), checksum);
    return 0;
}
