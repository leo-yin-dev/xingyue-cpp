// reg_hog3.cu — 寄存器压力实验 v3：64 个累加器（dot-product 微内核的雏形）
// 编译 PTX:  nvcc -ptx reg_hog3.cu -o reg_hog3.ptx
// 看真实用量: nvcc -cubin -arch=sm_75 reg_hog3.cu -o reg_hog3.cubin -Xptxas -v
// 强制溢出:   nvcc -cubin -arch=sm_75 reg_hog3.cu -o reg_hog3-r32.cubin -maxrregcount=32 -Xptxas -v
//             nvcc -cubin -arch=sm_75 reg_hog3.cu -o reg_hog3-r24.cubin -maxrregcount=24 -Xptxas -v
// 看点: acc[k] 在整个 j 循环里持续累加，64 个值必须同时存活；
//       最后才求和，float 加法不可结合，编译器没法提前合并——这次真的压得住寄存器。
//       寄存器上限不够时，ptxas -v 报 spill stores/loads（溢出到 local memory）。
#include <cuda_runtime.h>

__global__ void reg_hog3(const float* a, const float* b, float* out, int n) {
    float acc[64];
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;
    for (int k = 0; k < 64; k++) acc[k] = 0.0f;
    for (int j = 0; j < 16; j++) {
        float x = a[i + j * n];
        for (int k = 0; k < 64; k++) acc[k] += x * b[j + k * n];
    }
    float v = 0.0f;
    for (int k = 0; k < 64; k++) v += acc[k];
    out[i] = v;
}
