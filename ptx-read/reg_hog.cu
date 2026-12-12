// reg_hog.cu — 寄存器压力实验：64 个 float 的局部数组占多少寄存器
// 编译 PTX:  nvcc -ptx reg_hog.cu -o reg_hog.ptx
// 看真实用量: nvcc -cubin -arch=sm_75 reg_hog.cu -o reg_hog.cubin -Xptxas -v
// 强制溢出:   nvcc -cubin -arch=sm_75 reg_hog.cu -o reg_hog_r32.cubin -maxrregcount=32 -Xptxas -v
// 看点: PTX 的 .reg 是虚拟的（想要多少声明多少）；真实分配、溢出看 ptxas -v 的
//       "Used N registers" 和 "spill stores / spill loads"。
#include <cuda_runtime.h>

__global__ void reg_hog(const float* in, float* out, int n) {
    float tmp[64];
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;
    for (int k = 0; k < 64; k++) tmp[k] = in[i + k * n] + (float)k;
    float v = 0.0f;
    for (int k = 0; k < 64; k++) v += tmp[k];
    out[i] = v;
}
