// reg_hog2.cu — 寄存器压力实验 v2：链式依赖让 64 个 float 必须同时存活
// 编译 PTX:  nvcc -ptx reg_hog2.cu -o reg_hog2.ptx
// 看真实用量: nvcc -cubin -arch=sm_75 reg_hog2.cu -o reg_hog2.cubin -Xptxas -v
// 强制溢出:   nvcc -cubin -arch=sm_75 reg_hog2.cu -o reg_hog2-r32.cubin -maxrregcount=32 -Xptxas -v
//             nvcc -cubin -arch=sm_75 reg_hog2.cu -o reg_hog2-r24.cubin -maxrregcount=24 -Xptxas -v
// 看点: tmp[k] 依赖 tmp[k-1]，编译器无法把数组消掉（v1 版被重算优化，0 spill）；
//       寄存器不够时 ptxas -v 会报告 spill stores / spill loads（溢出到 local memory）。
#include <cuda_runtime.h>

__global__ void reg_hog2(const float* in, float* out, int n) {
    float tmp[64];
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;
    tmp[0] = in[i];
    for (int k = 1; k < 64; k++) tmp[k] = tmp[k - 1] * 1.0001f + (float)k;
    float v = 0.0f;
    for (int k = 0; k < 64; k++) v += tmp[k];
    out[i] = v;
}
