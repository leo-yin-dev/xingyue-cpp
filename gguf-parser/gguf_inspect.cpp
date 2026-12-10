// gguf_inspect.cpp — 防御式 GGUF 解析器：坏输入返回错误信息，不崩溃
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror gguf_inspect.cpp -o gguf_inspect
//       g++ -std=c++17 -g -fsanitize=address,undefined gguf_inspect.cpp -o gguf_inspect_asan
// 运行: ./gguf_inspect model.gguf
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
constexpr uint64_t kMaxTensorCount = 1u << 20;
constexpr uint64_t kMaxKvCount = 1u << 16;
constexpr uint64_t kMaxStringLen = 1u << 24;  // 16MB，chat_template 级别的上限
constexpr uint32_t kMaxDims = 8;

enum class KVType : uint32_t {
    U8 = 0, I8 = 1, U16 = 2, I16 = 3, U32 = 4, I32 = 5,
    F32 = 6, Bool = 7, Str = 8, Arr = 9, U64 = 10, I64 = 11, F64 = 12,
};

struct TypeInfo { const char* name; uint32_t block; uint32_t size; };

const std::map<uint32_t, TypeInfo>& type_table() {
    static const std::map<uint32_t, TypeInfo> t = {
        {0, {"F32", 1, 4}},      {1, {"F16", 1, 2}},
        {2, {"Q4_0", 32, 18}},   {3, {"Q4_1", 32, 20}},
        {6, {"Q5_0", 32, 22}},   {7, {"Q5_1", 32, 24}},
        {8, {"Q8_0", 32, 34}},   {9, {"Q8_1", 32, 36}},
        {10, {"Q2_K", 256, 84}}, {11, {"Q3_K", 256, 110}},
        {12, {"Q4_K", 256, 144}}, {13, {"Q5_K", 256, 176}},
        {14, {"Q6_K", 256, 210}}, {15, {"Q8_K", 256, 292}},
    };
    return t;
}

uint64_t elem_size(KVType t) {
    switch (t) {
        case KVType::U8: case KVType::I8: case KVType::Bool: return 1;
        case KVType::U16: case KVType::I16: return 2;
        case KVType::U32: case KVType::I32: case KVType::F32: return 4;
        case KVType::U64: case KVType::I64: case KVType::F64: return 8;
        default: return 0;
    }
}

struct Cursor {
    const uint8_t* base;
    uint64_t size;
    uint64_t pos = 0;
    const char* err = nullptr;
    uint64_t err_pos = 0;

    bool fail(const char* m) {
        if (!err) { err = m; err_pos = pos; }
        return false;
    }
    bool need(uint64_t n) {
        if (n > size - pos) return fail("unexpected end of file");
        return true;
    }
    template <typename T>
    bool read(T& v) {
        if (!need(sizeof(T))) return false;
        std::memcpy(&v, base + pos, sizeof(T));
        pos += sizeof(T);
        return true;
    }
    bool read_str(std::string& s) {
        uint64_t n = 0;
        if (!read(n)) return false;
        if (n > kMaxStringLen) return fail("string length exceeds limit");
        if (!need(n)) return fail("string length exceeds file");
        s.assign(reinterpret_cast<const char*>(base + pos), static_cast<size_t>(n));
        pos += n;
        return true;
    }
    bool skip(uint64_t n) {
        if (!need(n)) return false;
        pos += n;
        return true;
    }
};

bool skip_value(Cursor& c, KVType t, int depth = 0) {
    if (depth > 4) return c.fail("metadata array nesting too deep");
    switch (t) {
        case KVType::U8: case KVType::I8: case KVType::Bool: return c.skip(1);
        case KVType::U16: case KVType::I16: return c.skip(2);
        case KVType::U32: case KVType::I32: case KVType::F32: return c.skip(4);
        case KVType::U64: case KVType::I64: case KVType::F64: return c.skip(8);
        case KVType::Str: {
            std::string s;
            return c.read_str(s);
        }
        case KVType::Arr: {
            uint32_t et = 0;
            uint64_t n = 0;
            if (!c.read(et) || !c.read(n)) return false;
            if (n > c.size) return c.fail("array count exceeds file size");
            const KVType e = static_cast<KVType>(et);
            if (e == KVType::Str) {
                for (uint64_t i = 0; i < n; ++i) {
                    std::string s;
                    if (!c.read_str(s)) return false;
                }
                return true;
            }
            if (e == KVType::Arr) return c.fail("nested metadata array not supported");
            const uint64_t es = elem_size(e);
            if (es == 0) return c.fail("unknown array element type");
            if (n > c.size / es) return c.fail("array payload exceeds file size");
            return c.skip(n * es);
        }
        default:
            return c.fail("unknown metadata value type");
    }
}

int report(const Cursor& c) {
    std::fprintf(stderr, "error: %s (at byte %" PRIu64 ")\n",
                 c.err ? c.err : "unknown", c.err_pos);
    return 1;
}

struct TensorInfo {
    std::string name;
    std::vector<uint64_t> dims;
    uint32_t type = 0;
    uint64_t offset = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s model.gguf\n", argv[0]);
        return 2;
    }
    const int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { std::perror("open"); return 2; }
    struct stat st{};
    if (fstat(fd, &st) != 0) { std::perror("fstat"); return 2; }
    const uint64_t fsize = static_cast<uint64_t>(st.st_size);
    if (fsize < 24) {
        std::fprintf(stderr, "error: file too small (%" PRIu64 " bytes)\n", fsize);
        return 1;
    }
    void* map = mmap(nullptr, static_cast<size_t>(fsize), PROT_READ, MAP_PRIVATE, fd, 0);
    if (map == MAP_FAILED) { std::perror("mmap"); return 2; }

    Cursor c{static_cast<const uint8_t*>(map), fsize};

    uint32_t magic = 0;
    if (!c.read(magic)) return report(c);
    if (magic != kGgufMagic) {
        std::fprintf(stderr, "error: bad magic 0x%08X (expect 0x%08X) at byte 0\n",
                     magic, kGgufMagic);
        return 1;
    }
    uint32_t version = 0;
    uint64_t tensor_count = 0, kv_count = 0;
    if (!c.read(version) || !c.read(tensor_count) || !c.read(kv_count)) return report(c);
    if (version < 1 || version > 3) {
        std::fprintf(stderr, "error: unsupported version %u (expect 1..3) at byte 4\n", version);
        return 1;
    }
    if (tensor_count == 0 || tensor_count > kMaxTensorCount) {
        std::fprintf(stderr, "error: implausible tensor_count %" PRIu64 " at byte 8\n", tensor_count);
        return 1;
    }
    if (kv_count > kMaxKvCount) {
        std::fprintf(stderr, "error: implausible kv_count %" PRIu64 " at byte 16\n", kv_count);
        return 1;
    }

    printf("file         : %s (%" PRIu64 " bytes)\n", argv[1], fsize);
    printf("header       : version %u, tensors %" PRIu64 ", kv %" PRIu64 "\n",
           version, tensor_count, kv_count);

    uint64_t alignment = 32;
    for (uint64_t i = 0; i < kv_count; ++i) {
        std::string key;
        uint32_t type = 0;
        if (!c.read_str(key) || !c.read(type)) return report(c);
        if (key == "general.alignment" && type == static_cast<uint32_t>(KVType::U32)) {
            uint32_t a = 0;
            if (!c.read(a)) return report(c);
            if (a == 0 || (a & (a - 1)) != 0) {
                std::fprintf(stderr, "error: alignment %u is not a power of two\n", a);
                return 1;
            }
            alignment = a;
            continue;
        }
        if (!skip_value(c, static_cast<KVType>(type))) return report(c);
    }
    printf("metadata     : %" PRIu64 " entries, alignment %" PRIu64 "\n", kv_count, alignment);

    std::vector<TensorInfo> tensors;
    tensors.reserve(static_cast<size_t>(tensor_count));
    for (uint64_t i = 0; i < tensor_count; ++i) {
        TensorInfo t;
        uint32_t n_dims = 0;
        if (!c.read_str(t.name) || !c.read(n_dims)) return report(c);
        if (n_dims > kMaxDims) {
            std::fprintf(stderr, "error: tensor '%s' has %u dims (max %u)\n",
                         t.name.c_str(), n_dims, kMaxDims);
            return 1;
        }
        t.dims.resize(n_dims);
        for (uint32_t d = 0; d < n_dims; ++d) {
            if (!c.read(t.dims[d])) return report(c);
        }
        if (!c.read(t.type) || !c.read(t.offset)) return report(c);
        tensors.push_back(std::move(t));
    }
    const uint64_t info_end = c.pos;
    const uint64_t data_start = (info_end + alignment - 1) / alignment * alignment;
    printf("tensor info  : %zu entries, info_end %" PRIu64 "\n", tensors.size(), info_end);
    if (data_start > fsize) {
        std::fprintf(stderr, "error: data section starts beyond EOF (%" PRIu64 " > %" PRIu64 ")\n",
                     data_start, fsize);
        return 1;
    }
    const uint64_t data_bytes = fsize - data_start;

    uint64_t total_params = 0;
    for (const TensorInfo& t : tensors) {
        const auto it = type_table().find(t.type);
        if (it == type_table().end()) {
            std::fprintf(stderr, "error: tensor '%s' has unknown type id %u\n",
                         t.name.c_str(), t.type);
            return 1;
        }
        uint64_t numel = 1;
        for (uint64_t d : t.dims) {
            if (__builtin_mul_overflow(numel, d, &numel)) {
                std::fprintf(stderr, "error: tensor '%s' element count overflows\n", t.name.c_str());
                return 1;
            }
        }
        if (numel % it->second.block != 0) {
            std::fprintf(stderr, "error: tensor '%s' numel %" PRIu64 " not divisible by block %u\n",
                         t.name.c_str(), numel, it->second.block);
            return 1;
        }
        const uint64_t tbytes = numel / it->second.block * it->second.size;
        if (t.offset % alignment != 0) {
            std::fprintf(stderr, "error: tensor '%s' offset %" PRIu64 " not aligned to %" PRIu64 "\n",
                         t.name.c_str(), t.offset, alignment);
            return 1;
        }
        if (t.offset > data_bytes || tbytes > data_bytes - t.offset) {
            std::fprintf(stderr,
                         "error: tensor '%s' data beyond EOF (offset %" PRIu64 " + %" PRIu64
                         " > data %" PRIu64 ")\n",
                         t.name.c_str(), t.offset, tbytes, data_bytes);
            return 1;
        }
        total_params += numel;
    }
    printf("data section : starts at %" PRIu64 " (aligned %" PRIu64 "), %" PRIu64 " bytes\n",
           data_start, alignment, data_bytes);
    printf("tensor bounds: OK (%zu/%zu inside file)\n", tensors.size(), tensors.size());
    const double bits = total_params ? static_cast<double>(data_bytes) * 8.0 / static_cast<double>(total_params) : 0.0;
    printf("params       : %" PRIu64 ", avg %.3f bit/param\n", total_params, bits);

    munmap(map, static_cast<size_t>(fsize));
    close(fd);
    return 0;
}
