// quant_err.cpp — 量化误差实测：真实权重上比较 Q4_0 / Q5_0 / Q8_0 / Q4_K / Q6_K
// 参考实现移植自 llama.cpp ggml-quants.c（dequantize_row_*，标量版）
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror quant_err.cpp -o quant_err
// 运行: ./quant_err ref.gguf cand.gguf output.weight [--n 1048576] [--speed] [--dump 16]
#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <chrono>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr uint32_t kGgufMagic = 0x46554747;
constexpr uint64_t kMaxStringLen = 1u << 24;

enum class KVType : uint32_t {
    U8 = 0, I8 = 1, U16 = 2, I16 = 3, U32 = 4, I32 = 5,
    F32 = 6, Bool = 7, Str = 8, Arr = 9, U64 = 10, I64 = 11, F64 = 12,
};

struct Cursor {
    const uint8_t* base;
    uint64_t size;
    uint64_t pos = 0;
    bool ok = true;

    bool need(uint64_t n) {
        if (n > size - pos) { ok = false; return false; }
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
        if (n > kMaxStringLen || !need(n)) { ok = false; return false; }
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

uint64_t elem_size(KVType t) {
    switch (t) {
        case KVType::U8: case KVType::I8: case KVType::Bool: return 1;
        case KVType::U16: case KVType::I16: return 2;
        case KVType::U32: case KVType::I32: case KVType::F32: return 4;
        case KVType::U64: case KVType::I64: case KVType::F64: return 8;
        default: return 0;
    }
}

bool skip_value(Cursor& c, KVType t) {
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
            if (n > c.size) { c.ok = false; return false; }
            const KVType e = static_cast<KVType>(et);
            if (e == KVType::Str) {
                for (uint64_t i = 0; i < n; ++i) {
                    std::string s;
                    if (!c.read_str(s)) return false;
                }
                return true;
            }
            const uint64_t es = elem_size(e);
            if (es == 0 || n > c.size / es) { c.ok = false; return false; }
            return c.skip(n * es);
        }
        default: c.ok = false; return false;
    }
}

struct TensorInfo {
    std::string name;
    uint64_t numel = 0;
    uint32_t type = 0;
    uint64_t file_off = 0;
};

struct GgufFile {
    const uint8_t* base = nullptr;
    uint64_t size = 0;
    std::vector<TensorInfo> tensors;
    bool open(const char* path);
    const TensorInfo* find(const std::string& name) const {
        for (const auto& t : tensors) if (t.name == name) return &t;
        return nullptr;
    }
};

bool GgufFile::open(const char* path) {
    const int fd = ::open(path, O_RDONLY);
    if (fd < 0) { std::perror("open"); return false; }
    struct stat st{};
    if (fstat(fd, &st) != 0) { std::perror("fstat"); return false; }
    size = static_cast<uint64_t>(st.st_size);
    void* m = mmap(nullptr, static_cast<size_t>(size), PROT_READ, MAP_PRIVATE, fd, 0);
    if (m == MAP_FAILED) { std::perror("mmap"); return false; }
    base = static_cast<const uint8_t*>(m);
    Cursor c{base, size};
    uint32_t magic = 0, version = 0;
    uint64_t ntensors = 0, nkv = 0;
    if (!c.read(magic) || !c.read(version) || !c.read(ntensors) || !c.read(nkv) ||
        magic != kGgufMagic) {
        std::fprintf(stderr, "bad gguf: %s\n", path);
        return false;
    }
    uint64_t alignment = 32;
    for (uint64_t i = 0; i < nkv && c.ok; ++i) {
        std::string key;
        uint32_t type = 0;
        if (!c.read_str(key) || !c.read(type)) break;
        if (key == "general.alignment" && type == static_cast<uint32_t>(KVType::U32)) {
            uint32_t a = 0;
            if (!c.read(a)) break;
            alignment = a;
            continue;
        }
        if (!skip_value(c, static_cast<KVType>(type))) break;
    }
    for (uint64_t i = 0; i < ntensors && c.ok; ++i) {
        TensorInfo t;
        uint32_t nd = 0;
        if (!c.read_str(t.name) || !c.read(nd) || nd > 8) { c.ok = false; break; }
        t.numel = 1;
        for (uint32_t d = 0; d < nd; ++d) {
            uint64_t dim = 0;
            if (!c.read(dim)) { c.ok = false; break; }
            t.numel *= dim;
        }
        uint64_t off = 0;
        if (!c.read(t.type) || !c.read(off)) { c.ok = false; break; }
        t.file_off = off;
        tensors.push_back(t);
    }
    if (!c.ok) { std::fprintf(stderr, "parse failed: %s\n", path); return false; }
    const uint64_t data_start = (c.pos + alignment - 1) / alignment * alignment;
    for (auto& t : tensors) t.file_off += data_start;
    return true;
}

float fp16_to_fp32(uint16_t h) {
    const uint32_t sign = static_cast<uint32_t>(h & 0x8000) << 16;
    const uint32_t exp = (h >> 10) & 0x1F;
    const uint32_t man = h & 0x3FF;
    uint32_t bits = 0;
    if (exp == 0) {
        if (man == 0) {
            bits = sign;
        } else {
            float v = static_cast<float>(man) / 1024.0f;
            return sign ? -v * std::ldexp(1.0f, -14) : v * std::ldexp(1.0f, -14);
        }
    } else if (exp == 0x1F) {
        bits = sign | 0x7F800000u | (man << 13);
    } else {
        bits = sign | ((exp - 15 + 127) << 23) | (man << 13);
    }
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

#pragma pack(push, 1)
struct block_q4_0 { uint16_t d; uint8_t qs[16]; };
struct block_q5_0 { uint16_t d; uint8_t qh[4]; uint8_t qs[16]; };
struct block_q8_0 { uint16_t d; int8_t qs[32]; };
struct block_q4_K { uint16_t d; uint16_t dmin; uint8_t scales[12]; uint8_t qs[128]; };
struct block_q6_K { uint8_t ql[128]; uint8_t qh[64]; int8_t scales[16]; uint16_t d; };
#pragma pack(pop)
static_assert(sizeof(block_q4_0) == 18, "q4_0");
static_assert(sizeof(block_q5_0) == 22, "q5_0");
static_assert(sizeof(block_q8_0) == 34, "q8_0");
static_assert(sizeof(block_q4_K) == 144, "q4_K");
static_assert(sizeof(block_q6_K) == 210, "q6_K");

void dequant_q4_0(const block_q4_0* x, float* y, int64_t k) {
    const int64_t nb = k / 32;
    for (int64_t i = 0; i < nb; i++) {
        const float d = fp16_to_fp32(x[i].d);
        for (int j = 0; j < 16; ++j) {
            const int x0 = (x[i].qs[j] & 0x0F) - 8;
            const int x1 = (x[i].qs[j] >> 4) - 8;
            y[i * 32 + j + 0] = x0 * d;
            y[i * 32 + j + 16] = x1 * d;
        }
    }
}

void dequant_q5_0(const block_q5_0* x, float* y, int64_t k) {
    const int64_t nb = k / 32;
    for (int64_t i = 0; i < nb; i++) {
        const float d = fp16_to_fp32(x[i].d);
        uint32_t qh = 0;
        std::memcpy(&qh, x[i].qh, sizeof qh);
        for (int j = 0; j < 16; ++j) {
            const uint8_t xh_0 = ((qh >> (j + 0)) << 4) & 0x10;
            const uint8_t xh_1 = ((qh >> (j + 12))) & 0x10;
            const int x0 = ((x[i].qs[j] & 0x0F) | xh_0) - 16;
            const int x1 = ((x[i].qs[j] >> 4) | xh_1) - 16;
            y[i * 32 + j + 0] = x0 * d;
            y[i * 32 + j + 16] = x1 * d;
        }
    }
}

void dequant_q8_0(const block_q8_0* x, float* y, int64_t k) {
    const int64_t nb = k / 32;
    for (int64_t i = 0; i < nb; i++) {
        const float d = fp16_to_fp32(x[i].d);
        for (int j = 0; j < 32; ++j) y[i * 32 + j] = x[i].qs[j] * d;
    }
}

void get_scale_min_k4(int j, const uint8_t* q, uint8_t* d, uint8_t* m) {
    if (j < 4) {
        *d = q[j] & 63;
        *m = q[j + 4] & 63;
    } else {
        *d = (q[j + 4] & 0xF) | ((q[j - 4] >> 6) << 4);
        *m = (q[j + 4] >> 4) | ((q[j - 0] >> 6) << 4);
    }
}

void dequant_q4_K(const block_q4_K* x, float* y, int64_t k) {
    const int64_t nb = k / 256;
    for (int64_t i = 0; i < nb; i++) {
        const uint8_t* q = x[i].qs;
        const float d = fp16_to_fp32(x[i].d);
        const float dmin = fp16_to_fp32(x[i].dmin);
        int is = 0;
        uint8_t sc = 0, m = 0;
        for (int j = 0; j < 256; j += 64) {
            get_scale_min_k4(is + 0, x[i].scales, &sc, &m);
            const float d1 = d * sc;
            const float m1 = dmin * m;
            get_scale_min_k4(is + 1, x[i].scales, &sc, &m);
            const float d2 = d * sc;
            const float m2 = dmin * m;
            for (int l = 0; l < 32; ++l) *y++ = d1 * (q[l] & 0xF) - m1;
            for (int l = 0; l < 32; ++l) *y++ = d2 * (q[l] >> 4) - m2;
            q += 32;
            is += 2;
        }
    }
}

void dequant_q6_K(const block_q6_K* x, float* y, int64_t k) {
    const int64_t nb = k / 256;
    for (int64_t i = 0; i < nb; i++) {
        const float d = fp16_to_fp32(x[i].d);
        const uint8_t* ql = x[i].ql;
        const uint8_t* qh = x[i].qh;
        const int8_t* sc = x[i].scales;
        for (int n = 0; n < 256; n += 128) {
            for (int l = 0; l < 32; ++l) {
                const int is = l / 16;
                const int8_t q1 = (int8_t)((ql[l + 0] & 0xF) | (((qh[l] >> 0) & 3) << 4)) - 32;
                const int8_t q2 = (int8_t)((ql[l + 32] & 0xF) | (((qh[l] >> 2) & 3) << 4)) - 32;
                const int8_t q3 = (int8_t)((ql[l + 0] >> 4) | (((qh[l] >> 4) & 3) << 4)) - 32;
                const int8_t q4 = (int8_t)((ql[l + 32] >> 4) | (((qh[l] >> 6) & 3) << 4)) - 32;
                y[l + 0] = d * sc[is + 0] * q1;
                y[l + 32] = d * sc[is + 2] * q2;
                y[l + 64] = d * sc[is + 4] * q3;
                y[l + 96] = d * sc[is + 6] * q4;
            }
            y += 128;
            ql += 64;
            qh += 32;
            sc += 8;
        }
    }
}

struct TypeMeta { const char* name; uint32_t block; uint32_t size; };

bool type_meta(uint32_t t, TypeMeta* m) {
    switch (t) {
        case 0: *m = {"F32", 1, 4}; return true;
        case 1: *m = {"F16", 1, 2}; return true;
        case 2: *m = {"Q4_0", 32, 18}; return true;
        case 6: *m = {"Q5_0", 32, 22}; return true;
        case 8: *m = {"Q8_0", 32, 34}; return true;
        case 12: *m = {"Q4_K", 256, 144}; return true;
        case 14: *m = {"Q6_K", 256, 210}; return true;
        default: return false;
    }
}

bool dequant_row(uint32_t type, const uint8_t* src, float* dst, uint64_t n) {
    switch (type) {
        case 0: std::memcpy(dst, src, n * sizeof(float)); return true;
        case 1:
            for (uint64_t i = 0; i < n; ++i) {
                uint16_t h = 0;
                std::memcpy(&h, src + 2 * i, 2);
                dst[i] = fp16_to_fp32(h);
            }
            return true;
        case 2: dequant_q4_0(reinterpret_cast<const block_q4_0*>(src), dst, static_cast<int64_t>(n)); return true;
        case 6: dequant_q5_0(reinterpret_cast<const block_q5_0*>(src), dst, static_cast<int64_t>(n)); return true;
        case 8: dequant_q8_0(reinterpret_cast<const block_q8_0*>(src), dst, static_cast<int64_t>(n)); return true;
        case 12: dequant_q4_K(reinterpret_cast<const block_q4_K*>(src), dst, static_cast<int64_t>(n)); return true;
        case 14: dequant_q6_K(reinterpret_cast<const block_q6_K*>(src), dst, static_cast<int64_t>(n)); return true;
        default: return false;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr,
                     "usage: %s ref.gguf cand.gguf tensor [--n N] [--speed] [--dump N]\n",
                     argv[0]);
        return 2;
    }
    const char* ref_path = argv[1];
    const char* cand_path = argv[2];
    const std::string tensor_name = argv[3];
    uint64_t n = 1u << 20;
    bool speed = false;
    int dump = 0;
    uint64_t blocks = 0;
    const char* blocks_csv = nullptr;
    for (int i = 4; i < argc; ++i) {
        if (std::strcmp(argv[i], "--n") == 0 && i + 1 < argc) {
            n = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--speed") == 0) {
            speed = true;
        } else if (std::strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
            dump = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--blocks") == 0 && i + 1 < argc) {
            blocks = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--blocks-csv") == 0 && i + 1 < argc) {
            blocks = 256;
            blocks_csv = argv[++i];
        }
    }

    GgufFile ref, cand;
    if (!ref.open(ref_path) || !cand.open(cand_path)) return 1;
    const TensorInfo* rt = ref.find(tensor_name);
    const TensorInfo* ct = cand.find(tensor_name);
    if (rt == nullptr || ct == nullptr) {
        std::fprintf(stderr, "tensor %s not found\n", tensor_name.c_str());
        return 1;
    }
    TypeMeta rmeta{}, cmeta{};
    if (!type_meta(rt->type, &rmeta) || !type_meta(ct->type, &cmeta)) {
        std::fprintf(stderr, "unsupported type\n");
        return 1;
    }
    n = std::min(n, rt->numel);
    n = std::min(n, ct->numel);
    n -= n % cmeta.block;

    std::vector<float> xr(static_cast<size_t>(n)), xc(static_cast<size_t>(n));
    if (!dequant_row(rt->type, ref.base + rt->file_off, xr.data(), n) ||
        !dequant_row(ct->type, cand.base + ct->file_off, xc.data(), n)) {
        std::fprintf(stderr, "dequantize failed\n");
        return 1;
    }

    double sse = 0.0, sa = 0.0, sb = 0.0, sab = 0.0, maxabs = 0.0;
    for (uint64_t i = 0; i < n; ++i) {
        const double a = xr[i], b = xc[i];
        const double e = a - b;
        sse += e * e;
        sa += a * a;
        sb += b * b;
        sab += a * b;
        maxabs = std::max(maxabs, std::fabs(e));
    }
    const double mse = sse / static_cast<double>(n);
    const double cos = sab / (std::sqrt(sa) * std::sqrt(sb) + 1e-30);
    const double sqnr = 10.0 * std::log10(sa / (sse + 1e-30));

    std::printf("ref  : %s [%s] %s, %" PRIu64 " weights\n", ref_path,
                tensor_name.c_str(), rmeta.name, rt->numel);
    std::printf("cand : %s [%s] %s (%.3f bit/weight)\n", cand_path,
                tensor_name.c_str(), cmeta.name,
                8.0 * static_cast<double>(cmeta.size) / cmeta.block);
    std::printf("n=%" PRIu64 "  mse=%.4e  rmse=%.4e  max=%.4e  cos=%.6f  sqnr=%.2f dB\n",
                n, mse, std::sqrt(mse), maxabs, cos, sqnr);

    if (blocks > 0 && n >= blocks) {
        const uint64_t nb = n / blocks;
        std::vector<double> rmses(static_cast<size_t>(nb));
        double worst = -1.0;
        uint64_t worst_i = 0;
        for (uint64_t b = 0; b < nb; ++b) {
            double s = 0.0;
            for (uint64_t i = 0; i < blocks; ++i) {
                const double e = static_cast<double>(xr[b * blocks + i]) -
                                 static_cast<double>(xc[b * blocks + i]);
                s += e * e;
            }
            rmses[b] = std::sqrt(s / static_cast<double>(blocks));
            if (rmses[b] > worst) { worst = rmses[b]; worst_i = b; }
        }
        std::vector<double> sorted = rmses;
        std::sort(sorted.begin(), sorted.end());
        const auto pick = [&sorted](double q) {
            const size_t idx = static_cast<size_t>(q * static_cast<double>(sorted.size() - 1));
            return sorted[idx];
        };
        if (blocks_csv != nullptr) {
            FILE* f = std::fopen(blocks_csv, "w");
            if (f != nullptr) {
                for (uint64_t b = 0; b < nb; ++b) {
                    std::fprintf(f, "%" PRIu64 ",%.6e\n", b, rmses[b]);
                }
                std::fclose(f);
            }
        }
        std::printf("per-%" PRIu64 " block rmse: min=%.4e p50=%.4e p95=%.4e max=%.4e (worst block #%" PRIu64 ")\n",
                    blocks, sorted.front(), pick(0.50), pick(0.95), sorted.back(), worst_i);
    }

    if (dump > 0) {
        const int lim = std::min(dump, static_cast<int>(n));
        for (int i = 0; i < lim; ++i) std::printf("%.7f\n", xr[i]);
        std::printf("---\n");
        for (int i = 0; i < lim; ++i) std::printf("%.7f\n", xc[i]);
    }

    if (speed) {
        const uint64_t sn = std::min<uint64_t>(n, 4u << 20);
        std::vector<float> tmp(static_cast<size_t>(sn));
        const auto t0 = std::chrono::steady_clock::now();
        const int reps = 5;
        for (int r = 0; r < reps; ++r) {
            dequant_row(ct->type, cand.base + ct->file_off, tmp.data(), sn);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double ns = static_cast<double>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        const double per_w = ns / (static_cast<double>(sn) * reps);
        const double bw = (static_cast<double>(cmeta.size) / cmeta.block) / per_w;
        std::printf("dequant: %.2f ns/weight, %.2f GB/s (%s, %" PRIu64 " weights x %d)\n",
                    per_w, bw, cmeta.name, sn, reps);
    }
    return 0;
}
