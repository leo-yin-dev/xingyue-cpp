// vecadd_unsigned.cu — 边界判断的「消失」实验 2：n 声明成 unsigned
// 编译: nvcc -ptx variants/vecadd_unsigned.cu -o vecadd_unsigned.ptx
// 看点: setp 的指令后缀从 .s32 变成 .u32 —— 有符号比较换成了无符号比较。
//       当 n > 2^31-1 且 i 因 int 溢出变负时，i 被转成 unsigned 参与比较，
//       负数下标会「通过」边界检查（推演，见素材.md）。
#include <cuda_runtime.h>

__global__ void vecadd_unsigned(const float* a, const float* b, float* c, unsigned int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = a[i] + b[i];
}
