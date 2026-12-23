// divergent_fat.cu：2 路发散，每路 16 次乘加循环（成本太高，编译器放弃谓词化）。
// 实测 SASS（sm_75）：@!P0 BRA 真分支，两段循环体串行、各自 EXIT；
// 无 BSSY/BSYNC——两路没有汇合点（if/else 后无代码），硬件不需要分支同步栈。
__global__ void divergent_fat(int* y) {
  int tid = threadIdx.x;
  int s = 1;
  if (tid < 16) {
    for (int i = 0; i < 16; ++i) s = s * 2 + tid;
    y[tid] = s;
  } else {
    for (int i = 0; i < 16; ++i) s = s * 3 + tid;
    y[tid] = s;
  }
}
