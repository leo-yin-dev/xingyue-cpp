// vecadd_else.cu — 边界判断的「消失」实验 1：if 只护住取值，写回在 if 外面
// 编译: nvcc -ptx variants/vecadd_else.cu -o vecadd_else.ptx
// 看点: PTX 里没有 bra，只有 @%p 谓词化的 ld.global；但 st.global 是无条件执行。
#include <cuda_runtime.h>

__global__ void vecadd_else(const float* a, const float* b, float* c, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    float v = 0.0f;
    if (i < n)
        v = a[i] + b[i];
    c[i] = v;  // 这句在 if 外面：i >= n 时照样越界写
}
