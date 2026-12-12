#!/bin/bash
# run_all2.sh — 第二轮：fatbin/cuobjdump 核查、真溢出寄存器实验、cvta.to.shared
set -u
OUT="${1:-raw}"
mkdir -p "$OUT"
P() { printf '\n===== %s =====\n' "$1"; }

P "23 完整链接的二进制（无 GPU 也能链接）"
nvcc -O2 vecadd.cu -o "$OUT/vecadd" 2>&1 ; echo "exit=$?"
ls -l "$OUT/vecadd"

P "24 cuobjdump -ptx：从链接后二进制抽 PTX（Day08 口径核查）"
cuobjdump -ptx "$OUT/vecadd" 2>&1 ; echo "exit=$?"

P "25 cuobjdump -ptx：从 -cubin fatbin 抽 PTX（核查）"
cuobjdump -ptx "$OUT/vecadd-fatbin.cubin" 2>&1 ; echo "exit=$?"

P "26 cuobjdump --list-text / --list-elf：fatbin 里有什么"
cuobjdump --list-text "$OUT/vecadd-fatbin.cubin" 2>&1 ; echo "exit=$?"
cuobjdump --list-elf "$OUT/vecadd" 2>&1 ; echo "exit=$?"

P "27 nvcc -fatbin 对照"
nvcc -fatbin vecadd.cu -o "$OUT/vecadd.fatbin" 2>&1 ; echo "exit=$?"
ls -l "$OUT/vecadd.fatbin"
cuobjdump -ptx "$OUT/vecadd.fatbin" 2>&1 ; echo "exit=$?"

P "28 reg_hog2：链式依赖版，ptxas -v"
nvcc -cubin -arch=sm_75 reg_hog2.cu -o "$OUT/reg_hog2.cubin" -Xptxas -v 2>&1 ; echo "exit=$?"

P "29 reg_hog2：-maxrregcount=32"
nvcc -cubin -arch=sm_75 reg_hog2.cu -o "$OUT/reg_hog2-r32.cubin" -maxrregcount=32 -Xptxas -v 2>&1 ; echo "exit=$?"

P "30 reg_hog2：-maxrregcount=24"
nvcc -cubin -arch=sm_75 reg_hog2.cu -o "$OUT/reg_hog2-r24.cubin" -maxrregcount=24 -Xptxas -v 2>&1 ; echo "exit=$?"

P "31 reg_hog2：-maxrregcount=20"
nvcc -cubin -arch=sm_75 reg_hog2.cu -o "$OUT/reg_hog2-r20.cubin" -maxrregcount=20 -Xptxas -v 2>&1 ; echo "exit=$?"

P "32 reg_hog2：cuobjdump -res-usage 对照"
for c in reg_hog2.cubin reg_hog2-r32.cubin reg_hog2-r24.cubin reg_hog2-r20.cubin; do
  echo "---- $c ----"
  cuobjdump -res-usage "$OUT/$c" 2>&1
done

P "33 reg_hog2 的 PTX .reg 声明（虚拟寄存器）"
nvcc -ptx reg_hog2.cu -o "$OUT/reg_hog2.ptx" 2>&1 ; echo "exit=$?"
grep -E '^[[:space:]]*\.reg' "$OUT/reg_hog2.ptx"

P "34 cvta_shared：通用指针转 shared 空间"
nvcc -ptx variants/cvta_shared.cu -o "$OUT/cvta_shared.ptx" 2>&1 ; echo "exit=$?"
grep -v '^//' "$OUT/cvta_shared.ptx" | grep -v '^$'

P "35 各架构 PTX 精确统计（inspect_ptx.py）"
for arch in sm_52 sm_70 sm_75 sm_80 sm_90; do
  echo "---- $arch ----"
  python3 inspect_ptx.py "$OUT/vecadd-$arch.ptx" | head -4
  grep '^\.version' "$OUT/vecadd-$arch.ptx"
done

P "36 SASS 指令条数（.text 段非空指令行）"
awk '/\.text\._Z6vecaddPKfS0_Pfi/{f=1} f && /\/\*[0-9a-f]{4}\*\// && !/^\s*\/\*/ {n++} f && /\.L_x_1/{print n}' "$OUT/vecadd-sm75.cubin" > /dev/null 2>&1 || true
cuobjdump -sass "$OUT/vecadd-sm75.cubin" | awk '/Function :/{f=1;n=0;next} f && /\/\*[0-9a-f]+\*\//{n++} f && /\.\.\.\.\.\.\.\.\.\.$/{print "SASS 指令(含尾部BRA):", n; f=0}'

P "ALL2 DONE"
