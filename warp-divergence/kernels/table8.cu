// table8.cu：查表替代 switch（无分支）。预期 SASS：LDC 常量加载 + 存回，无 BRA。
__constant__ int table[8] = {1, 2, 3, 4, 5, 6, 7, 8};

__global__ void table8(int* y) {
  int tid = threadIdx.x;
  y[tid] = table[tid % 8];
}
