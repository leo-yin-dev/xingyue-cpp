// vecadd_i64.cu — 下标换成 long long，索引运算的 PTX 长什么样
// 编译: nvcc -ptx variants/vecadd_i64.cu -o vecadd_i64.ptx
// 看点: %ctaid/%ntid/%tid 都是 32 位，先 cvt.s64.s32 扩成 64 位再算；
//       乘法变成 mul.lo.s64（64 位乘法的低 64 位）。
#include <cuda_runtime.h>

__global__ void vecadd_i64(const float* a, const float* b, float* c, long long n) {
    long long i = (long long)blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = a[i] + b[i];
}
