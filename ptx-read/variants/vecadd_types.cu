// vecadd_types.cu — mul.wide.s32 为什么不是普通乘法：换元素类型看偏移计算
// 编译: nvcc -ptx variants/vecadd_types.cu -o vecadd_types.ptx
// 看点: char 版（sizeof=1）没有乘法；float 版（sizeof=4）mul.wide.s32 扩成 64 位；
//       double 版（sizeof=8）乘法之后还要 shl.b64 左移 3 位。
#include <cuda_runtime.h>

__global__ void vecadd_char(const char* a, const char* b, char* c, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = a[i] + b[i];
}

__global__ void vecadd_double(const double* a, const double* b, double* c, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = a[i] + b[i];
}
