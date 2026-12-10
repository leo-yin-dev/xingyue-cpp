// block_manager.cpp — 块大小 4/8/16/32/64 扫描：尾浪费 vs 块表 vs gather 带宽
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror block_manager.cpp -o block_manager
// 运行: ./block_manager
//
// 与 reserve_sim 同一负载（64 条序列，长度 uniform(100,1000)，池 48,000 槽）。
// 每槽 = 1 个 token 的 KV 向量，kDim=1024（4KB/槽，让工作集超出 L3，
// 量到的是内存带宽而不是缓存命中）。分页部分把块大小做成运行时参数：
//   尾浪费：每秒序列最后一块没填满的槽位
//   块表开销：峰值时所有活跃序列的块表项数 × 4 字节
//   gather 带宽：按块跳读历史 KV（真实指针追逐）
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

namespace {

constexpr int kDim = 1024;      // 4KB per token slot
constexpr int kPoolSlots = 48000;
constexpr int kNumSeq = 64;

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
    long long peak_reserved = 0, peak_used = 0;
    long long peak_table_entries = 0;
    long long total_reads = 0;
    double wall_ms = 0.0, checksum = 0.0;
};

Result run_paged(const std::vector<int>& lens, int block) {
    Result r;
    const int nblocks = kPoolSlots / block;
    std::vector<float> pool(static_cast<size_t>(nblocks) * block * kDim, 0.f);
    std::vector<int> free_blocks(nblocks);
    for (int b = 0; b < nblocks; ++b) free_blocks[b] = b;

    struct Slot { std::vector<int> table; int len = 0; };
    std::vector<Slot> seqs(kNumSeq);
    std::vector<char> finished(kNumSeq, 0);
    size_t next_seq = 0;
    long long active = 0;

    auto t0 = Clock::now();
    for (;;) {
        while (next_seq < seqs.size()) { ++next_seq; ++active; }
        if (active == 0) break;
        long long used = 0, table_entries = 0;
        std::vector<int> done;
        for (int i = 0; i < kNumSeq; ++i) {
            if (finished[i]) continue;
            Slot& s = seqs[i];
            bool stalled = false;
            if (s.len % block == 0 && s.len < lens[i]) {
                if (free_blocks.empty()) stalled = true;
                else { s.table.push_back(free_blocks.back()); free_blocks.pop_back(); }
            }
            if (!stalled) {
                const int b = s.table.back();
                const int off = s.len % block;
                write_token(&pool[(static_cast<size_t>(b) * block + off) * kDim],
                            static_cast<float>(s.len));
                ++s.len;
                float acc = 0.f;
                for (size_t k = 0; k + 1 < s.table.size(); ++k) {
                    const float* base = &pool[static_cast<size_t>(s.table[k]) * block * kDim];
                    for (int t = 0; t < block; ++t) acc += read_token(base + t * kDim);
                }
                const int last = static_cast<int>(s.table.size()) - 1;
                const float* base = &pool[static_cast<size_t>(s.table[last]) * block * kDim];
                for (int t = 0; t <= off; ++t) acc += read_token(base + t * kDim);
                r.checksum += acc;
                r.total_reads += s.len;
            }
            used += s.len;
            table_entries += static_cast<long long>(s.table.size());
            if (s.len >= lens[i]) { finished[i] = 1; done.push_back(i); }
        }
        // 峰值统计放在释放之前：刚跑完的序列这一步还占着块
        r.peak_used = std::max(r.peak_used, used);
        r.peak_reserved = std::max(r.peak_reserved, table_entries * block);
        r.peak_table_entries = std::max(r.peak_table_entries, table_entries);
        for (int i : done) {
            for (int b : seqs[i].table) free_blocks.push_back(b);
            seqs[i].table.clear();
            --active;
            ++r.completed;
        }
        ++r.steps;
    }
    r.wall_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

}  // namespace

int main() {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> len_dist(100, 1000);
    std::vector<int> lens(kNumSeq);
    long long total = 0;
    for (int& l : lens) { l = len_dist(rng); total += l; }
    std::printf("workload: seq=%d total_tokens=%lld pool=%d slot=%dKB\n",
                kNumSeq, total, kPoolSlots, kDim * 4 / 1024);
    std::printf("%-6s %9s %8s %8s %9s %8s %9s %10s\n",
                "block", "reserved", "used", "waste%", "table_B", "steps", "wall_ms", "read_GB/s");
    double total_checksum = 0.0;
    for (int block : {4, 8, 16, 32, 64}) {
        const Result r = run_paged(lens, block);
        const double waste = r.peak_reserved > 0
            ? 100.0 * static_cast<double>(r.peak_reserved - r.peak_used) / r.peak_reserved : 0.0;
        const double gbps = r.wall_ms > 0
            ? static_cast<double>(r.total_reads) * kDim * 4.0 / (r.wall_ms * 1e6) : 0.0;
        std::printf("%-6d %9lld %8lld %7.1f%% %9lld %8lld %9.1f %10.1f\n",
                    block, r.peak_reserved, r.peak_used, waste,
                    r.peak_table_entries * 4, r.steps, r.wall_ms, gbps);
        total_checksum += r.checksum;
    }
    std::printf("checksum-sum=%.1f\n", total_checksum);
    return 0;
}
