// gguf_dump.cpp — 不依赖任何库，直接 mmap 读 GGUF
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror gguf_dump.cpp -o gguf_dump
// 运行: ./gguf_dump model.gguf            # 概览：头部 + 元数据摘要 + tensor 统计
//       ./gguf_dump model.gguf --all      # 逐条列出所有 tensor
//       ./gguf_dump model.gguf --meta     # 逐条列出所有 metadata KV
#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr uint32_t kGgufMagic = 0x46554747;  // "GGUF" little-endian

// GGUF metadata value 类型
enum class KVType : uint32_t {
    U8 = 0, I8 = 1, U16 = 2, I16 = 3, U32 = 4, I32 = 5,
    F32 = 6, Bool = 7, Str = 8, Arr = 9, U64 = 10, I64 = 11, F64 = 12,
};

// ggml tensor 类型（部分）
struct TypeInfo { const char* name; int block; int size; };
const std::map<uint32_t, TypeInfo>& type_table() {
    static const std::map<uint32_t, TypeInfo> t = {
        {0, {"F32", 1, 4}},     {1, {"F16", 1, 2}},
        {2, {"Q4_0", 32, 18}},  {3, {"Q4_1", 32, 20}},
        {6, {"Q5_0", 32, 22}},  {7, {"Q5_1", 32, 24}},
        {8, {"Q8_0", 32, 34}},  {9, {"Q8_1", 32, 36}},
        {10, {"Q2_K", 256, 84}}, {11, {"Q3_K", 256, 110}},
        {12, {"Q4_K", 256, 144}}, {13, {"Q5_K", 256, 176}},
        {14, {"Q6_K", 256, 210}}, {15, {"Q8_K", 256, 292}},
    };
    return t;
}

struct Cursor {
    const uint8_t* base;
    size_t size;
    size_t pos = 0;
    bool ok = true;

    bool need(size_t n) {
        if (pos + n > size) { ok = false; return false; }
        return true;
    }
    template <typename T>
    T read() {
        T v{};
        if (!need(sizeof(T))) return v;
        std::memcpy(&v, base + pos, sizeof(T));
        pos += sizeof(T);
        return v;
    }
    std::string read_str() {
        const uint64_t n = read<uint64_t>();
        if (!ok || !need(n)) { ok = false; return {}; }
        std::string s(reinterpret_cast<const char*>(base + pos), n);
        pos += n;
        return s;
    }
    void skip(size_t n) {
        if (!need(n)) return;
        pos += n;
    }
};

std::string preview(const std::string& s, size_t max_len = 48) {
    if (s.size() <= max_len) return s;
    return s.substr(0, max_len) + "...";
}

// 读一个 value 并打印摘要；返回消耗是否成功
void print_value(Cursor& c, KVType type, const std::string& key, bool full) {
    switch (type) {
        case KVType::U8: std::printf("%u", c.read<uint8_t>()); break;
        case KVType::I8: std::printf("%d", c.read<int8_t>()); break;
        case KVType::U16: std::printf("%u", c.read<uint16_t>()); break;
        case KVType::I16: std::printf("%d", c.read<int16_t>()); break;
        case KVType::U32: std::printf("%u", c.read<uint32_t>()); break;
        case KVType::I32: std::printf("%d", c.read<int32_t>()); break;
        case KVType::U64: std::printf("%" PRIu64, c.read<uint64_t>()); break;
        case KVType::I64: std::printf("%" PRId64, c.read<int64_t>()); break;
        case KVType::F32: std::printf("%g", static_cast<double>(c.read<float>())); break;
        case KVType::F64: std::printf("%g", c.read<double>()); break;
        case KVType::Bool: std::printf("%s", c.read<uint8_t>() ? "true" : "false"); break;
        case KVType::Str: {
            const std::string s = c.read_str();
            if (full && s.size() < 96) {
                std::printf("\"%s\"", preview(s, 88).c_str());
            } else {
                std::printf("str[%zu bytes] \"%s\"", s.size(), preview(s, 40).c_str());
            }
            break;
        }
        case KVType::Arr: {
            const uint32_t elem_type = c.read<uint32_t>();
            const uint64_t n = c.read<uint64_t>();
            std::printf("arr[type=%u, n=%" PRIu64 "]", elem_type, n);
            const KVType et = static_cast<KVType>(elem_type);
            if (et == KVType::Str) {
                // 字符串数组：只读长度和少量样例，避免把 15 万 token 全打印
                const size_t show = std::min<uint64_t>(n, full ? 3 : 0);
                for (uint64_t i = 0; i < n; ++i) {
                    const uint64_t len = c.read<uint64_t>();
                    if (!c.ok || !c.need(len)) break;
                    if (static_cast<uint64_t>(i) < show) {
                        const std::string s(reinterpret_cast<const char*>(c.base + c.pos), len);
                        std::printf(" \"%s\"", preview(s, 16).c_str());
                    }
                    c.skip(len);
                }
            } else {
                const size_t elem_size = (et == KVType::U8 || et == KVType::I8 || et == KVType::Bool) ? 1
                    : (et == KVType::U16 || et == KVType::I16) ? 2
                    : (et == KVType::F64 || et == KVType::U64 || et == KVType::I64) ? 8 : 4;
                c.skip(n * elem_size);
            }
            (void)key;
            break;
        }
    }
}

void skip_value(Cursor& c, KVType type) {
    switch (type) {
        case KVType::U8: case KVType::I8: case KVType::Bool: c.skip(1); break;
        case KVType::U16: case KVType::I16: c.skip(2); break;
        case KVType::U32: case KVType::I32: case KVType::F32: c.skip(4); break;
        case KVType::U64: case KVType::I64: case KVType::F64: c.skip(8); break;
        case KVType::Str: {
            const uint64_t n = c.read<uint64_t>();
            c.skip(n);
            break;
        }
        case KVType::Arr: {
            const uint32_t elem_type = c.read<uint32_t>();
            const uint64_t n = c.read<uint64_t>();
            const KVType et = static_cast<KVType>(elem_type);
            if (et == KVType::Str) {
                for (uint64_t i = 0; i < n && c.ok; ++i) {
                    const uint64_t len = c.read<uint64_t>();
                    c.skip(len);
                }
            } else {
                const size_t elem_size = (et == KVType::U8 || et == KVType::I8 || et == KVType::Bool) ? 1
                    : (et == KVType::U16 || et == KVType::I16) ? 2
                    : (et == KVType::F64 || et == KVType::U64 || et == KVType::I64) ? 8 : 4;
                c.skip(n * elem_size);
            }
            break;
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s model.gguf [--all|--meta]\n", argv[0]);
        return 2;
    }
    bool show_all_tensors = false, show_all_meta = false;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--all") == 0) { show_all_tensors = true; show_all_meta = true; }
        else if (std::strcmp(argv[i], "--meta") == 0) { show_all_meta = true; }
    }

    const char* path = argv[1];
    const int fd = open(path, O_RDONLY);
    if (fd < 0) { std::perror("open"); return 1; }
    struct stat st{};
    if (fstat(fd, &st) != 0) { std::perror("fstat"); return 1; }
    const size_t file_size = static_cast<size_t>(st.st_size);
    void* map = mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map == MAP_FAILED) { std::perror("mmap"); return 1; }

    Cursor c{static_cast<const uint8_t*>(map), file_size};

    const uint32_t magic = c.read<uint32_t>();
    std::printf("== header ==\n");
    std::printf("magic        : %c%c%c%c (0x%08X)\n",
                c.base[0], c.base[1], c.base[2], c.base[3], magic);
    if (magic != kGgufMagic) {
        std::fprintf(stderr, "not a GGUF file\n");
        return 1;
    }
    const uint32_t version = c.read<uint32_t>();
    const uint64_t tensor_count = c.read<uint64_t>();
    const uint64_t kv_count = c.read<uint64_t>();
    std::printf("version      : %u\n", version);
    std::printf("tensors      : %" PRIu64 "\n", tensor_count);
    std::printf("metadata_kv  : %" PRIu64 "\n", kv_count);
    std::printf("file_size    : %zu bytes\n", file_size);

    // ---- metadata ----
    uint64_t alignment = 32;
    std::printf("\n== metadata (%" PRIu64 " kv) ==\n", kv_count);
    for (uint64_t i = 0; i < kv_count && c.ok; ++i) {
        const std::string key = c.read_str();
        const KVType type = static_cast<KVType>(c.read<uint32_t>());
        const bool full = show_all_meta;
        if (key == "general.alignment" && type == KVType::U32) {
            alignment = c.read<uint32_t>();
            std::printf("[%2" PRIu64 "] %-38s = %" PRIu64 " (used as alignment)\n", i, key.c_str(), alignment);
            continue;
        }
        if (full || i < 12) {
            std::printf("[%2" PRIu64 "] %-38s = ", i, key.c_str());
            print_value(c, type, key, full);
            std::printf("\n");
        } else {
            skip_value(c, type);
        }
    }
    std::printf("alignment    : %" PRIu64 " bytes\n", alignment);

    // ---- tensor info ----
    struct TensorInfo {
        std::string name;
        std::vector<uint64_t> dims;
        uint32_t type = 0;
        uint64_t offset = 0;
        uint64_t numel = 1;
        uint64_t bytes = 0;
        size_t info_end = 0;
    };
    std::vector<TensorInfo> tensors;
    tensors.reserve(tensor_count);
    for (uint64_t i = 0; i < tensor_count && c.ok; ++i) {
        TensorInfo t;
        t.name = c.read_str();
        const uint32_t n_dims = c.read<uint32_t>();
        t.dims.resize(n_dims);
        for (uint32_t d = 0; d < n_dims; ++d) t.dims[d] = c.read<uint64_t>();
        t.type = c.read<uint32_t>();
        t.offset = c.read<uint64_t>();
        for (uint64_t d : t.dims) t.numel *= d;
        const auto it = type_table().find(t.type);
        if (it != type_table().end()) {
            t.bytes = t.numel / it->second.block * it->second.size;
        }
        t.info_end = c.pos;
        tensors.push_back(std::move(t));
    }
    const size_t data_start = (c.pos + alignment - 1) / alignment * alignment;
    std::printf("\n== tensor info ==\n");
    std::printf("info_end     : %zu\n", c.pos);
    std::printf("data_start   : %zu (aligned to %" PRIu64 ")\n", data_start, alignment);
    std::printf("data_bytes   : %zu\n", file_size > data_start ? file_size - data_start : 0);

    std::map<uint32_t, int> type_count;
    uint64_t total_bytes = 0;
    bool bounds_ok = true;
    for (const TensorInfo& t : tensors) {
        type_count[t.type] += 1;
        total_bytes += t.bytes;
        if (data_start + t.offset + t.bytes > file_size) bounds_ok = false;
    }
    std::printf("tensor bytes : %" PRIu64 "\n", total_bytes);
    std::printf("bounds check : %s\n", bounds_ok ? "OK" : "FAILED");

    std::printf("\n== tensors (%zu) ==\n", tensors.size());
    const size_t limit = show_all_tensors ? tensors.size() : 10;
    for (size_t i = 0; i < tensors.size() && i < limit; ++i) {
        const TensorInfo& t = tensors[i];
        const auto it = type_table().find(t.type);
        const char* tn = it != type_table().end() ? it->second.name : "?";
        std::printf("%-32s dims=[", t.name.c_str());
        for (size_t d = 0; d < t.dims.size(); ++d) {
            std::printf("%s%" PRIu64, d ? "," : "", t.dims[d]);
        }
        std::printf("] type=%-5s offset=%" PRIu64 " file_off=%zu bytes=%" PRIu64 "\n",
                    tn, t.offset, static_cast<size_t>(data_start + t.offset), t.bytes);
    }
    if (!show_all_tensors && tensors.size() > limit) {
        std::printf("... (%zu more, use --all)\n", tensors.size() - limit);
    }
    std::printf("\n== type summary ==\n");
    for (const auto& [tid, cnt] : type_count) {
        const auto it = type_table().find(tid);
        std::printf("%-5s : %d tensors\n", it != type_table().end() ? it->second.name : "?", cnt);
    }

    munmap(map, file_size);
    close(fd);
    return c.ok ? 0 : 1;
}
