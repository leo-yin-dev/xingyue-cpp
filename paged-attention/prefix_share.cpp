// prefix_share.cpp — 前缀共享与引用计数：100 条请求共享 512 token 的 system prompt
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror prefix_share.cpp -o prefix_share
// 运行: ./prefix_share
//
// 对比两种分页分配：
//   no-share : 每条请求自己存一份前缀 KV（512 token）+ 自己的生成
//   shared   : 前缀块只存一份；每条请求只借自己的生成块
// 池 48,000 槽、块 16；请求自己的长度 uniform(100,500)。
// 进场按「前缀 + 自己全长」的块数预检（调度器按最坏情况放行，避免死锁）；
// 共享模式下前缀只分配一次，模拟 Copy-on-Write 之前的只读共享阶段。
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

namespace {

constexpr int kDim = 1024;      // 4KB per token slot
constexpr int kBlock = 16;
constexpr int kPoolSlots = 48000;
constexpr int kNumSeq = 100;
constexpr int kPrefix = 512;

using Clock = std::chrono::steady_clock;

inline void write_token(float* slot, float v) {
    for (int i = 0; i < kDim; ++i) slot[i] = v + static_cast<float>(i) * 1e-6f;
}
inline float read_token(const float* slot) {
    float acc = 0.f;
    for (int i = 0; i < kDim; ++i) acc += slot[i];
    return acc;
}

struct Result {
    long long steps = 0, completed = 0;
    long long peak_active = 0, peak_blocks = 0;
    double wall_ms = 0.0, checksum = 0.0;
};

Result run(const std::vector<int>& own, bool shared) {
    Result r;
    const int nblocks = kPoolSlots / kBlock;
    std::vector<float> pool(static_cast<size_t>(nblocks) * kBlock * kDim, 0.f);
    std::vector<int> free_blocks(nblocks);
    for (int b = 0; b < nblocks; ++b) free_blocks[b] = b;

    std::vector<int> prefix_blocks;
    if (shared) {
        for (int i = 0; i < kPrefix / kBlock; ++i) {
            const int b = free_blocks.back();
            free_blocks.pop_back();
            prefix_blocks.push_back(b);
            float* base = &pool[static_cast<size_t>(b) * kBlock * kDim];
            for (int t = 0; t < kBlock; ++t) write_token(base + t * kDim, 0.001f * t);
        }
    }

    struct Slot {
        std::vector<int> table;   // [前缀块(仅 no-share)] + 自己的块
        int own_start = 0;        // 自己块表的起始下标
        int len = 0;
    };
    std::vector<Slot> seqs(kNumSeq);
    std::vector<char> finished(kNumSeq, 0);
    size_t next_seq = 0;
    long long active = 0;

    auto t0 = Clock::now();
    for (;;) {
        while (next_seq < seqs.size()) {
            Slot& s = seqs[next_seq];
            const int need_own = (own[next_seq] + kBlock - 1) / kBlock;
            const int need_prefix = shared ? 0 : kPrefix / kBlock;
            if (static_cast<int>(free_blocks.size()) < need_prefix + need_own) break;
            for (int i = 0; i < need_prefix; ++i) {
                const int b = free_blocks.back();
                free_blocks.pop_back();
                s.table.push_back(b);
                float* base = &pool[static_cast<size_t>(b) * kBlock * kDim];
                for (int t = 0; t < kBlock; ++t) write_token(base + t * kDim, 0.001f * t);
            }
            s.own_start = static_cast<int>(s.table.size());
            for (int i = 0; i < need_own; ++i) {
                s.table.push_back(free_blocks.back());
                free_blocks.pop_back();
            }
            ++next_seq; ++active;
        }
        if (active == 0) break;

        for (int i = 0; i < kNumSeq; ++i) {
            if (finished[i] || static_cast<size_t>(i) >= next_seq) continue;  // 未进场
            Slot& s = seqs[i];
            const int b = s.table[s.own_start + s.len / kBlock];
            const int off = s.len % kBlock;
            write_token(&pool[(static_cast<size_t>(b) * kBlock + off) * kDim],
                        static_cast<float>(s.len));
            ++s.len;
            float acc = 0.f;
            const std::vector<int>& pre = shared ? prefix_blocks : s.table;
            const int pre_blocks = shared ? kPrefix / kBlock : kPrefix / kBlock;
            for (int k = 0; k < pre_blocks; ++k) {
                const float* base = &pool[static_cast<size_t>(pre[k]) * kBlock * kDim];
                for (int t = 0; t < kBlock; ++t) acc += read_token(base + t * kDim);
            }
            const int full = s.len / kBlock;
            for (int k = 0; k < full; ++k) {
                const float* base =
                    &pool[static_cast<size_t>(s.table[s.own_start + k]) * kBlock * kDim];
                for (int t = 0; t < kBlock; ++t) acc += read_token(base + t * kDim);
            }
            const int rem = s.len % kBlock;
            if (rem > 0) {
                const float* base =
                    &pool[static_cast<size_t>(s.table[s.own_start + full]) * kBlock * kDim];
                for (int t = 0; t < rem; ++t) acc += read_token(base + t * kDim);
            }
            r.checksum += acc;
            if (s.len >= own[i]) {
                for (int b2 : s.table) free_blocks.push_back(b2);
                s.table.clear();
                finished[i] = 1;
                --active;
                ++r.completed;
            }
        }
        r.peak_active = std::max(r.peak_active, active);
        r.peak_blocks = std::max<long long>(
            r.peak_blocks, static_cast<long long>(nblocks - free_blocks.size()));
        ++r.steps;
    }
    r.wall_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

void report(const char* name, const Result& r) {
    std::printf("%-8s steps=%4lld completed=%3lld peak_active=%3lld peak_blocks=%4lld "
                "peak_slots=%6lld wall=%8.1fms\n",
                name, r.steps, r.completed, r.peak_active, r.peak_blocks,
                r.peak_blocks * kBlock, r.wall_ms);
}

}  // namespace

int main() {
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> d(100, 500);
    std::vector<int> own(kNumSeq);
    long long total = 0;
    for (int& l : own) { l = d(rng); total += l; }
    std::printf("workload: seq=%d prefix=%d own=uniform(100,500) total_own=%lld "
                "pool=%d block=%d\n", kNumSeq, kPrefix, total, kPoolSlots, kBlock);

    const Result ns = run(own, false);
    report("no-share", ns);
    const Result sh = run(own, true);
    report("shared", sh);
    std::printf("checksum: no-share=%.1f shared=%.1f\n", ns.checksum, sh.checksum);
    return 0;
}
