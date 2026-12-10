// gqa_bench.cpp — decode 每步读历史 KV：头数配置对读带宽的影响
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror gqa_bench.cpp -o gqa_bench
// 运行: ./gqa_bench
//
// 按 qwen2.5-0.5b 的真实几何（24 层、head_dim=64、fp16 K/V），
// 分别按 MHA(14 KV 头) / GQA(4/2) / MQA(1) 分配历史 KV，
// 模拟 decode 一步把整段历史读一遍，统计 ms/step 与读带宽。
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

namespace {

constexpr long long kLayers = 24;
constexpr long long kHeadDim = 64;
constexpr long long kSides = 2;   // K 和 V
constexpr int kCtx = 2048;        // 单序列上下文
constexpr int kSteps = 20;        // decode 步数
using Clock = std::chrono::steady_clock;

// 把整段 KV 顺序读一遍（fp16 用 uint16_t 模拟），返回累加和防止被优化掉
double read_all(const std::vector<uint16_t>& kv) {
    long long acc = 0;
    for (uint16_t v : kv) acc += v;
    return static_cast<double>(acc);
}

}  // namespace

int main() {
    std::mt19937 rng(11);
    std::uniform_int_distribution<int> d(0, 65535);
    const long long heads[] = {14, 4, 2, 1};

    for (long long kvh : heads) {
        const long long elems = kLayers * kvh * kHeadDim * kSides * kCtx;
        const long long bytes = elems * 2;  // fp16
        std::vector<uint16_t> kv(static_cast<size_t>(elems));
        for (uint16_t& v : kv) v = static_cast<uint16_t>(d(rng));

        double best_ms = 1e30, checksum = 0.0;
        for (int rep = 0; rep < kSteps; ++rep) {
            auto t0 = Clock::now();
            checksum += read_all(kv);
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            best_ms = std::min(best_ms, ms);
        }
        const double gbps = static_cast<double>(bytes) / (best_ms * 1e6);
        std::printf("kv_heads=%2lld  bytes=%7.1f MiB  best=%7.2f ms/step  read=%6.1f GB/s\n",
                    kvh, static_cast<double>(bytes) / (1024.0 * 1024.0), best_ms, gbps);
        std::printf("             checksum=%.0f\n", checksum);
    }
    return 0;
}
