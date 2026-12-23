// predicated.cu：同样语义，用三元表达式（编译器生成谓词指令，无分支）。
// 预期 SASS：ISETP + SEL / 谓词 IMAD，没有 BRA。
__global__ void predicated(int* y) {
  int tid = threadIdx.x;
  y[tid] = (tid < 16) ? tid * 2 : tid * 3;
}
