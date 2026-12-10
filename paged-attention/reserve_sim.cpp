// reserve_sim.cpp — 预留浪费模拟：连续预留 vs 分页块表，三种请求长度分布
// 由 paged_kv.cpp（Day30 实验）扩展：加分布选择与逐 step 轨迹导出
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror reserve_sim.cpp -o reserve_sim
// 运行: ./reserve_sim uniform|bimodal|tail [--csv out.csv]
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror paged_kv.cpp -o paged_kv
// 运行: ./paged_kv
//
// 模拟 64 条序列共用一块固定大小的 KV 池，对比两种分配策略：
//   1) 连续分配：每条序列入场时按 kMaxLen 预留一整段（vLLM 之前的主流做法）
//   2) 分页块表：按 kBlock 个 token 一块，用多少借多少，块号记在块表里
// 每步每条活跃序列写 1 个 token 的 KV，并把历史 KV 全读一遍（decode 的访存形状）。
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace {

constexpr int kDim = 32;          // 每 token KV 向量维度（简化，真实是 64/128）
constexpr int kBlock = 16;        // 分页块大小（token 数）
constexpr int kMaxLen = 1024;     // 单序列预留长度上限（连续分配按它整段预留）
constexpr int kPoolSlots = 48000; // KV 池总槽位（token 数），约合 46.9 条满长序列
constexpr int kNumSeq = 64;       // 序列总数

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
    long long steps = 0;
    long long completed = 0;
    long long peak_reserved = 0;   // 峰值预留槽位
    long long peak_used = 0;       // 峰值实际写入槽位
    long long total_writes = 0;
    long long total_reads = 0;
    long long stalls = 0;          // 因池满被卡住的步数（分页模式）
    double wall_ms = 0.0;
    double checksum = 0.0;
    std::vector<long long> trace_reserved;
    std::vector<long long> trace_used;
};

// 连续分配：每条序列入场时占一整段 kMaxLen，池满则排队等空段
Result run_contiguous(const std::vector<int>& lens) {
    Result r;
    std::vector<float> pool(static_cast<size_t>(kPoolSlots) * kDim, 0.f);
    std::vector<int> free_starts;              // 空闲段起始槽位
    for (int s = 0; s + kMaxLen <= kPoolSlots; s += kMaxLen)
        free_starts.push_back(s);
    const long long total_segments = static_cast<long long>(free_starts.size());

    struct Slot { int start = -1; int len = 0; };
    std::vector<Slot> seqs(kNumSeq);
    size_t next_seq = 0;
    long long active = 0;

    auto t0 = Clock::now();
    for (;;) {
        // 入场：有空段就放一条新序列
        while (next_seq < seqs.size() && !free_starts.empty()) {
            seqs[next_seq].start = free_starts.back();
            free_starts.pop_back();
            seqs[next_seq].len = 0;
            ++next_seq;
            ++active;
        }
        if (active == 0) break;

        long long used = 0;
        for (int i = 0; i < kNumSeq; ++i) {
            Slot& s = seqs[i];
            if (s.start < 0) continue;
            // 写当前 token
            write_token(&pool[static_cast<size_t>(s.start + s.len) * kDim],
                        static_cast<float>(s.len));
            ++s.len;
            ++r.total_writes;
            // 读历史 KV（decode 形状：顺序读整段）
            float acc = 0.f;
            for (int t = 0; t < s.len; ++t)
                acc += read_token(&pool[static_cast<size_t>(s.start + t) * kDim]);
            r.checksum += acc;
            r.total_reads += s.len;
            used += s.len;
            if (s.len >= lens[i]) {
                free_starts.push_back(s.start);
                s.start = -1;
                --active;
                ++r.completed;
            }
        }
        r.peak_used = std::max(r.peak_used, used);
        const long long reserved = (total_segments - static_cast<long long>(free_starts.size())) * kMaxLen;
        r.peak_reserved = std::max(r.peak_reserved, reserved);
        r.trace_reserved.push_back(reserved);
        r.trace_used.push_back(used);
        ++r.steps;
    }
    r.wall_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

// 分页块表：按 kBlock 借块，块号写入每序列的块表
Result run_paged(const std::vector<int>& lens) {
    Result r;
    const int kBlocks = kPoolSlots / kBlock;
    std::vector<float> pool(static_cast<size_t>(kBlocks) * kBlock * kDim, 0.f);
    std::vector<int> free_blocks(kBlocks);
    for (int b = 0; b < kBlocks; ++b) free_blocks[b] = b;

    struct Slot {
        std::vector<int> table;   // 块表：逻辑块号 -> 物理块号
        int len = 0;
    };
    std::vector<Slot> seqs(kNumSeq);
    std::vector<char> finished(kNumSeq, 0);
    size_t next_seq = 0;
    long long active = 0;

    auto t0 = Clock::now();
    for (;;) {
        // 入场与分配解耦：先全部放进来，块不够时按步卡住（真实系统的抢占/等待）
        while (next_seq < seqs.size()) {
            seqs[next_seq].table.clear();
            seqs[next_seq].len = 0;
            ++next_seq;
            ++active;
        }
        if (active == 0) break;

        long long used = 0;
        for (int i = 0; i < kNumSeq; ++i) {
            if (finished[i]) continue;
            Slot& s = seqs[i];
            bool stalled = false;
            // 需要新块？块表里没有可借的块就本步卡住
            if (s.len % kBlock == 0 && s.len < lens[i]) {
                if (free_blocks.empty()) {
                    stalled = true;
                    ++r.stalls;
                } else {
                    s.table.push_back(free_blocks.back());
                    free_blocks.pop_back();
                }
            }
            if (!stalled) {
                const int b = s.table.back();
                const int off = s.len % kBlock;
                write_token(&pool[(static_cast<size_t>(b) * kBlock + off) * kDim],
                            static_cast<float>(s.len));
                ++s.len;
                ++r.total_writes;
                // 按块表读历史 KV：一块一块地读（真实内核也是按块 gather）
                float acc = 0.f;
                const int full = s.len / kBlock;
                for (int blk = 0; blk < full; ++blk) {
                    const float* base = &pool[static_cast<size_t>(s.table[blk]) * kBlock * kDim];
                    for (int t = 0; t < kBlock; ++t) acc += read_token(base + t * kDim);
                }
                const int rem = s.len % kBlock;
                if (rem > 0) {
                    const float* base = &pool[static_cast<size_t>(s.table[full]) * kBlock * kDim];
                    for (int t = 0; t < rem; ++t) acc += read_token(base + t * kDim);
                }
                r.checksum += acc;
                r.total_reads += s.len;
                used += s.len;
            }
            if (s.len >= lens[i]) {
                for (int b : s.table) free_blocks.push_back(b);
                s.table.clear();
                finished[i] = 1;
                --active;
                ++r.completed;
            }
        }
        long long allocated_blocks = 0;
        for (int i = 0; i < kNumSeq; ++i)
            if (!finished[i]) allocated_blocks += static_cast<long long>(seqs[i].table.size());
        r.peak_used = std::max(r.peak_used, used);
        r.peak_reserved = std::max(r.peak_reserved, allocated_blocks * kBlock);
        r.trace_reserved.push_back(allocated_blocks * kBlock);
        r.trace_used.push_back(used);
        ++r.steps;
    }
    r.wall_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

void report(const char* name, const Result& r) {
    const double waste = r.peak_reserved > 0
        ? 100.0 * static_cast<double>(r.peak_reserved - r.peak_used) / static_cast<double>(r.peak_reserved)
        : 0.0;
    const double gbps = r.wall_ms > 0
        ? static_cast<double>(r.total_reads) * kDim * 4.0 / (r.wall_ms * 1e6)
        : 0.0;
    std::printf("%-10s steps=%6lld completed=%2lld peak_reserved=%6lld peak_used=%6lld "
                "waste=%4.1f%% stalls=%7lld wall=%8.1fms read=%6.1fGB/s\n",
                name, r.steps, r.completed, r.peak_reserved, r.peak_used,
                waste, r.stalls, r.wall_ms, gbps);
}

}  // namespace

int main(int argc, char** argv) {
    const char* dist = argc > 1 ? argv[1] : "uniform";
    const char* csv_path = nullptr;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--csv") == 0 && i + 1 < argc) csv_path = argv[++i];
    }

    std::mt19937 rng(42);
    std::vector<int> lens(kNumSeq);
    if (std::strcmp(dist, "uniform") == 0) {
        std::uniform_int_distribution<int> d(100, 1000);
        for (int& l : lens) l = d(rng);
    } else if (std::strcmp(dist, "bimodal") == 0) {
        // 一半短请求（100-200），一半长请求（900-1000）
        std::uniform_int_distribution<int> pick(0, 1);
        std::uniform_int_distribution<int> ds(100, 200);
        std::uniform_int_distribution<int> dl(900, 1000);
        for (int& l : lens) l = pick(rng) ? dl(rng) : ds(rng);
    } else if (std::strcmp(dist, "tail") == 0) {
        // 重尾：多数短请求，少数接近上限（u^3 拉伸）
        std::uniform_real_distribution<double> u(0.0, 1.0);
        for (int& l : lens) l = 50 + static_cast<int>(950.0 * std::pow(u(rng), 3.0));
    } else {
        std::fprintf(stderr, "usage: %s uniform|bimodal|tail [--csv out.csv]\n", argv[0]);
        return 2;
    }
    long long total = 0;
    for (int l : lens) total += l;
    std::printf("workload: dist=%s seq=%d total_tokens=%lld pool=%d max_len_per_seq=%d block=%d\n",
                dist, kNumSeq, total, kPoolSlots, kMaxLen, kBlock);

    const Result c = run_contiguous(lens);
    report("contiguous", c);
    const Result p = run_paged(lens);
    report("paged", p);
    std::printf("checksum: contiguous=%.1f paged=%.1f\n", c.checksum, p.checksum);

    if (csv_path != nullptr && !c.trace_used.empty() && !p.trace_used.empty()) {
        FILE* f = std::fopen(csv_path, "w");
        if (f != nullptr) {
            std::fprintf(f, "step,contig_reserved,contig_used,paged_reserved,paged_used\n");
            const size_t n = std::max(c.trace_used.size(), p.trace_used.size());
            for (size_t i = 0; i < n; ++i) {
                const long long cr = i < c.trace_reserved.size() ? c.trace_reserved[i] : 0;
                const long long cu = i < c.trace_used.size() ? c.trace_used[i] : 0;
                const long long pr = i < p.trace_reserved.size() ? p.trace_reserved[i] : 0;
                const long long pu = i < p.trace_used.size() ? p.trace_used[i] : 0;
                std::fprintf(f, "%zu,%lld,%lld,%lld,%lld\n", i, cr, cu, pr, pu);
            }
            std::fclose(f);
            std::printf("csv: %s\n", csv_path);
        }
    }
    return 0;
}
