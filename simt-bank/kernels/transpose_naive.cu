// transpose_naive.cu —— 32×32 转置，__shared__ [32][32]，无 padding
// 冲突点：循环读 s[t][i]，相邻线程地址差 32 字 = 同一 bank → 32-way（真机行为，
// 本机无 GPU 未跑；此处只做编译验证，SASS 看地址常数 128 = 32 字 × 4B）
extern "C" __global__ void transpose_naive(const float* __restrict__ in,
                                           float* __restrict__ out)
{
    __shared__ float s[32][32];
    const int t = threadIdx.x;
    for (int i = 0; i < 32; ++i)
        s[t][i] = in[t * 32 + i];        // 合并搬入：相邻线程地址连续，无冲突
    __syncthreads();
    for (int i = 0; i < 32; ++i)
        out[i * 32 + t] = s[t][i];       // 转置读：stride 32 字 → 32-way 冲突
}
