// transpose_padded.cu —— 32×32 转置，__shared__ [32][33]，padding 一行之差
// 行宽 33 字：33 mod 32 = 1 → 相邻线程差 1 个 bank → 无冲突（SASS 地址常数 132 = 33 字 × 4B）
extern "C" __global__ void transpose_padded(const float* __restrict__ in,
                                            float* __restrict__ out)
{
    __shared__ float s[32][33];
    const int t = threadIdx.x;
    for (int i = 0; i < 32; ++i)
        s[t][i] = in[t * 32 + i];
    __syncthreads();
    for (int i = 0; i < 32; ++i)
        out[i * 32 + t] = s[t][i];       // 转置读：stride 33 字 → 无冲突
}
