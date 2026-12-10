// dequant_cost.cpp — Q4_0-style vs Q8_0-style block dequantization cost.
// build: g++ -std=c++17 -O2 -Wall -Wextra -Werror dequant_cost.cpp -o dequant_cost
//
// Both formats store 32 weights per block with one fp16 scale:
//   Q4: uint8 qs[16]  -> 32 signed 4-bit values, w = (q - 8) * d
//   Q8: int8  qs[32]  -> 32 signed 8-bit values, w = q * d
// Real Q4_K_M uses 256-weight super-blocks with sub-block scales;
// this microbench keeps one scale per 32 weights to isolate the
// nibble-unpacking cost that K-quants also pay.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {

struct BlockQ4 {
    _Float16 d;
    uint8_t qs[16];
};

struct BlockQ8 {
    _Float16 d;
    int8_t qs[32];
};

static_assert(sizeof(BlockQ4) == 18, "Q4_0 block: fp16 d + 16 bytes of 4-bit = 18");
static_assert(sizeof(BlockQ8) == 34, "Q8_0 block: fp16 d + 32 int8 = 34");

void dequant_q4(const BlockQ4* blocks, std::size_t n, float* out, float* acc) {
    float sum = *acc;
    for (std::size_t b = 0; b < n; ++b) {
        const float d = static_cast<float>(blocks[b].d);
        for (int i = 0; i < 16; ++i) {
            const uint8_t q = blocks[b].qs[i];
            out[b * 32 + i] = (static_cast<int>(q & 0x0F) - 8) * d;
            out[b * 32 + i + 16] = (static_cast<int>(q >> 4) - 8) * d;
        }
        sum += out[b * 32];
    }
    *acc = sum;
}

void dequant_q8(const BlockQ8* blocks, std::size_t n, float* out, float* acc) {
    float sum = *acc;
    for (std::size_t b = 0; b < n; ++b) {
        const float d = static_cast<float>(blocks[b].d);
        for (int i = 0; i < 32; ++i) {
            out[b * 32 + i] = static_cast<float>(blocks[b].qs[i]) * d;
        }
        sum += out[b * 32];
    }
    *acc = sum;
}

template <typename Fn>
double time_ms(Fn fn, int iters) {
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) fn();
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

}  // namespace

int main() {
    constexpr std::size_t kBlocks = 1u << 20;          // 1M blocks = 32M weights
    constexpr std::size_t kWeights = kBlocks * 32;
    constexpr int kIters = 8;

    std::mt19937 rng(42);
    std::normal_distribution<float> dist(0.0f, 0.05f);

    std::vector<float> original(kWeights);
    for (auto& v : original) v = dist(rng);

    std::vector<BlockQ4> q4(kBlocks);
    std::vector<BlockQ8> q8(kBlocks);
    std::vector<float> out(kWeights);
    float acc = 0.0f;

    // Quantize with one scale per 32-weight block.
    for (std::size_t b = 0; b < kBlocks; ++b) {
        float amax = 0.0f;
        for (int i = 0; i < 32; ++i) {
            amax = std::fmax(amax, std::fabs(original[b * 32 + i]));
        }
        q4[b].d = static_cast<_Float16>(amax / 8.0f);
        q8[b].d = static_cast<_Float16>(amax / 127.0f);
        const float d4 = static_cast<float>(q4[b].d);
        const float d8 = static_cast<float>(q8[b].d);
        for (int i = 0; i < 16; ++i) {
            auto q = [&](int j) {
                return static_cast<int>(std::lround(original[b * 32 + j] / d4));
            };
            const int lo = std::max(-8, std::min(7, q(i)));
            const int hi = std::max(-8, std::min(7, q(i + 16)));
            q4[b].qs[i] = static_cast<uint8_t>(((lo + 8) & 0x0F) |
                                               (((hi + 8) & 0x0F) << 4));
        }
        for (int i = 0; i < 32; ++i) {
            q8[b].qs[i] = static_cast<int8_t>(
                std::max(-128, std::min(127,
                    static_cast<int>(std::lround(original[b * 32 + i] / d8)))));
        }
    }

    const double q4_ms = time_ms([&] {
        dequant_q4(q4.data(), kBlocks, out.data(), &acc);
    }, kIters);
    const double q8_ms = time_ms([&] {
        dequant_q8(q8.data(), kBlocks, out.data(), &acc);
    }, kIters);

    // Quality: MSE and cosine similarity vs the original floats.
    auto stats = [&](auto dequant_fn, auto* blocks) {
        dequant_fn(blocks, kBlocks, out.data(), &acc);
        double se = 0.0, dot = 0.0, na = 0.0, nb = 0.0;
        for (std::size_t i = 0; i < kWeights; ++i) {
            const double diff = original[i] - out[i];
            se += diff * diff;
            dot += original[i] * out[i];
            na += original[i] * original[i];
            nb += out[i] * out[i];
        }
        return std::pair<double, double>{se / kWeights,
                                         dot / (std::sqrt(na) * std::sqrt(nb))};
    };

    const auto s4 = stats(dequant_q4, q4.data());
    const auto s8 = stats(dequant_q8, q8.data());

    const double total_weights = static_cast<double>(kWeights) * kIters;
    auto report = [&](const char* name, double ms, double bytes_per_block,
                      double mse, double cos) {
        const double bytes = static_cast<double>(kBlocks) * kIters * bytes_per_block;
        std::printf("%s: %.2f ms, %.2f Gweights/s, %.2f GB/s, "
                    "%.2f ns/weight, mse=%.3e, cos=%.6f\n",
                    name, ms, total_weights / (ms * 1e6),
                    bytes / (ms * 1e6), ms * 1e6 / total_weights,
                    mse, cos);
    };
    report("q4", q4_ms, 18.0, s4.first, s4.second);
    report("q8", q8_ms, 34.0, s8.first, s8.second);
    std::printf("q4/q8 time ratio: %.2f\n", q4_ms / q8_ms);
    return 0;
}
