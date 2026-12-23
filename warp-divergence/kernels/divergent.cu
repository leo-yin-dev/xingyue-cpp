// divergent.cu：2 路发散 kernel。tid<16 走 then，其余走 else。
// 实测（sm_75）：body 太便宜，被编译器整个谓词化——
// PTX 无 bra 只有 selp.b32；SASS 无 BRA 无 SSY，用 @!P0 SHF 谓词移位实现 tid*2。
// 想看真分支见 divergent_fat.cu；想看硬件分支栈（BSSY/BSYNC）见 switch8.cu。
__global__ void divergent(int* y) {
  int tid = threadIdx.x;
  if (tid < 16) {
    y[tid] = tid * 2;
  } else {
    y[tid] = tid * 3;
  }
}
