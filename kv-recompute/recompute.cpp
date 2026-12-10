// recompute.cpp — 没有 KV Cache 的世界：每生成一个 token 都重算全句
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror recompute.cpp -o recompute
// 运行: ./recompute
//
// 对照两种自回归实现：
//   1) no-cache：第 t 步把前 t 个 token 的 K/V 全部重算一遍，再做 attention
//   2) cache   ：每步只为新 token 算 K/V，历史 K/V 从缓存读
// 统计每步平均耗时与总矩阵乘次数（dim x dim 的投影 = 一次 matvec）。
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace {

constexpr int kDim = 32;   // 模型隐层维度（缩小以便在 CPU 上跑出多组数据）
constexpr int kHeads = 4;  // 单头即可说明问题，这里保留结构占位

using Clock = std::chrono::steady_clock;

struct Workspace {
    std::vector<float> x;    // [n][dim] 输入向量
    std::vector<float> wk;   // [dim][dim] K 投影
    std::vector<float> wv;   // [dim][dim] V 投影
    std::vector<float> k;    // [n][dim] 历史 K
    std::vector<float> v;    // [n][dim] 历史 V
    std::vector<float> q;    // [dim]
    std::vector<float> out;  // [dim]
};

float dot(const float* a, const float* b, int n) {
    float s = 0.f;
    for (int i = 0; i < n; ++i) s += a[i] * b[i];
    return s;
}

// 一次 dist x dist 的矩阵乘向量：dst = W * src
void matvec(const std::vector<float>& w, const float* src, float* dst) {
    for (int i = 0; i < kDim; ++i) {
        const float* row = &w[static_cast<size_t>(i) * kDim];
        float s = 0.f;
        for (int j = 0; j < kDim; ++j) s += row[j] * src[j];
        dst[i] = s;
    }
}

// 一步 attention：query 与 k[0..n) 做点积、softmax 加权 v
void attend(const Workspace& ws, int n, float* out) {
    std::vector<float> scores(static_cast<size_t>(n));
    float maxs = -1e30f;
    for (int t = 0; t < n; ++t) {
        scores[static_cast<size_t>(t)] =
            dot(ws.q.data(), &ws.k[static_cast<size_t>(t) * kDim], kDim) /
            std::sqrt(static_cast<float>(kDim));
        if (scores[static_cast<size_t>(t)] > maxs) maxs = scores[static_cast<size_t>(t)];
    }
    float sum = 0.f;
    for (int t = 0; t < n; ++t) {
        scores[static_cast<size_t>(t)] = std::exp(scores[static_cast<size_t>(t)] - maxs);
        sum += scores[static_cast<size_t>(t)];
    }
    for (int i = 0; i < kDim; ++i) out[i] = 0.f;
    for (int t = 0; t < n; ++t) {
        const float w = scores[static_cast<size_t>(t)] / sum;
        const float* vt = &ws.v[static_cast<size_t>(t) * kDim];
        for (int i = 0; i < kDim; ++i) out[i] += w * vt[i];
    }
}

struct Result { double ms_per_step; long long matvecs; double checksum; };

Result run_no_cache(Workspace& ws, int n) {
    Result r{0.0, 0, 0.0};
    auto t0 = Clock::now();
    for (int step = 0; step < n; ++step) {
        // 重算 0..step 全部 K/V
        for (int t = 0; t <= step; ++t) {
            matvec(ws.wk, &ws.x[static_cast<size_t>(t) * kDim], &ws.k[static_cast<size_t>(t) * kDim]);
            matvec(ws.wv, &ws.x[static_cast<size_t>(t) * kDim], &ws.v[static_cast<size_t>(t) * kDim]);
            r.matvecs += 2;
        }
        matvec(ws.wk, &ws.x[static_cast<size_t>(step) * kDim], ws.q.data());
        r.matvecs += 1;
        attend(ws, step + 1, ws.out.data());
        r.checksum += ws.out[0];
    }
    r.ms_per_step = std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
    return r;
}

Result run_cache(Workspace& ws, int n) {
    Result r{0.0, 0, 0.0};
    auto t0 = Clock::now();
    for (int step = 0; step < n; ++step) {
        // 只为新 token 算 K/V
        matvec(ws.wk, &ws.x[static_cast<size_t>(step) * kDim], &ws.k[static_cast<size_t>(step) * kDim]);
        matvec(ws.wv, &ws.x[static_cast<size_t>(step) * kDim], &ws.v[static_cast<size_t>(step) * kDim]);
        matvec(ws.wk, &ws.x[static_cast<size_t>(step) * kDim], ws.q.data());
        r.matvecs += 3;
        attend(ws, step + 1, ws.out.data());
        r.checksum += ws.out[0];
    }
    r.ms_per_step = std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
    return r;
}

}  // namespace

int main() {
    std::mt19937 rng(7);
    std::normal_distribution<float> nd(0.f, 0.1f);
    const int lens[] = {64, 256, 1024};
    const int reps[] = {10, 5, 2};
    std::printf("dim=%d heads=%d (single-head attention, scalar loops)\n", kDim, kHeads);
    for (size_t i = 0; i < sizeof(lens) / sizeof(lens[0]); ++i) {
        const int n = lens[i];
        Workspace ws;
        ws.x.resize(static_cast<size_t>(n) * kDim);
        for (float& f : ws.x) f = nd(rng);
        ws.wk.resize(static_cast<size_t>(kDim) * kDim);
        ws.wv.resize(static_cast<size_t>(kDim) * kDim);
        for (float& f : ws.wk) f = nd(rng);
        for (float& f : ws.wv) f = nd(rng);
        ws.k.resize(static_cast<size_t>(n) * kDim);
        ws.v.resize(static_cast<size_t>(n) * kDim);
        ws.q.resize(kDim);
        ws.out.resize(kDim);

        Result no_cache{1e30, 0, 0.0}, cache{1e30, 0, 0.0};
        for (int rep = 0; rep < reps[i]; ++rep) {
            Result a = run_no_cache(ws, n);
            if (a.ms_per_step < no_cache.ms_per_step) no_cache = a;
            Result b = run_cache(ws, n);
            if (b.ms_per_step < cache.ms_per_step) cache = b;
        }
        std::printf("n=%4d  no-cache: %8.3f ms/step matvecs=%7lld   cache: %8.3f ms/step matvecs=%6lld   speedup=%6.1fx\n",
                    n, no_cache.ms_per_step, no_cache.matvecs, cache.ms_per_step, cache.matvecs,
                    no_cache.ms_per_step / cache.ms_per_step);
        std::printf("        checksum(no-cache vs cache): %.3f vs %.3f\n", no_cache.checksum, cache.checksum);
    }
    return 0;
}
