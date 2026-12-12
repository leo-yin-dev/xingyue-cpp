#!/bin/bash
# run_all.sh — 无 GPU 机器上重跑 Day09 全部实验（在虚拟机 ~/ptx-read/ 里执行）
# 每步产物写进 ./raw/，一行命令对应一个文件，供 素材/Day09/raw/ 归档。
set -u
OUT="${1:-raw}"
mkdir -p "$OUT"
P() { printf '\n===== %s =====\n' "$1"; }

# ---- 主条：基线 55 行 PTX ----
P "01 nvcc -ptx（基线）"
nvcc -ptx vecadd.cu -o "$OUT/vecadd.ptx" ; echo "exit=$?"
wc -l "$OUT/vecadd.ptx"

P "02 去掉注释头后的 PTX 全文"
grep -v '^//' "$OUT/vecadd.ptx" | grep -v '^$' > "$OUT/vecadd-body.txt"
wc -l "$OUT/vecadd-body.txt"
cat "$OUT/vecadd-body.txt"

P "03 inspect_ptx.py 总览"
python3 inspect_ptx.py "$OUT/vecadd.ptx"

# ---- 主条：ptxas → cubin → SASS ----
P "04 ptxas 编 cubin（sm_75）"
ptxas -arch=sm_75 "$OUT/vecadd.ptx" -o "$OUT/vecadd-sm75.cubin" ; echo "exit=$?"
ls -l "$OUT/vecadd-sm75.cubin"

P "05 ptxas -v：真实寄存器分配"
ptxas -v -arch=sm_75 "$OUT/vecadd.ptx" -o "$OUT/vecadd-sm75.cubin"

P "06 fatbin：nvcc -cubin（默认架构）"
nvcc -cubin vecadd.cu -o "$OUT/vecadd-fatbin.cubin" ; echo "exit=$?"
ls -l "$OUT/vecadd-fatbin.cubin"

P "07 cuobjdump -ptx：从 fatbin 抽出嵌入的 PTX"
cuobjdump -ptx "$OUT/vecadd-fatbin.cubin"

P "08 cuobjdump -sass：SASS 反汇编"
cuobjdump -sass "$OUT/vecadd-sm75.cubin"

P "09 nvdisasm：SASS 反汇编（对照）"
nvdisasm "$OUT/vecadd-sm75.cubin"

P "10 cuobjdump -res-usage：资源用量"
cuobjdump -res-usage "$OUT/vecadd-sm75.cubin"

# ---- 主条：-arch 对比（Day08 留的作业）----
for arch in sm_52 sm_70 sm_75 sm_80 sm_90; do
  P "11 nvcc -ptx -arch=$arch"
  nvcc -ptx -arch="$arch" vecadd.cu -o "$OUT/vecadd-$arch.ptx" ; echo "exit=$?"
  head -1 "$OUT/vecadd-$arch.ptx"
  grep '^\.target' "$OUT/vecadd-$arch.ptx"
  grep -c '^\s*[a-z@]' "$OUT/vecadd-$arch.ptx" | xargs echo "指令/声明行(粗略):"
done

# ---- 主条：-G 调试 vs 默认 -O3 ----
P "12 nvcc -ptx -G（设备调试，不优化）"
nvcc -ptx -G vecadd.cu -o "$OUT/vecadd-G.ptx" ; echo "exit=$?"
wc -l "$OUT/vecadd-G.ptx"
grep -v '^//' "$OUT/vecadd-G.ptx" | grep -v '^$' | head -60

# ---- 主条：变体（cvta/mul.wide 对照）----
P "13 变体：if 护值不护写（vecadd_else）"
nvcc -ptx variants/vecadd_else.cu -o "$OUT/vecadd_else.ptx" ; echo "exit=$?"
grep -v '^//' "$OUT/vecadd_else.ptx" | grep -v '^$'

P "14 变体：unsigned n（vecadd_unsigned）"
nvcc -ptx variants/vecadd_unsigned.cu -o "$OUT/vecadd_unsigned.ptx" ; echo "exit=$?"
grep -v '^//' "$OUT/vecadd_unsigned.ptx" | grep -v '^$'

P "15 变体：char/double 元素（vecadd_types）"
nvcc -ptx variants/vecadd_types.cu -o "$OUT/vecadd_types.ptx" ; echo "exit=$?"
grep -v '^//' "$OUT/vecadd_types.ptx" | grep -v '^$'

P "16 变体：long long 下标（vecadd_i64）"
nvcc -ptx variants/vecadd_i64.cu -o "$OUT/vecadd_i64.ptx" ; echo "exit=$?"
grep -v '^//' "$OUT/vecadd_i64.ptx" | grep -v '^$'

P "17 变体：shared memory（shared_demo）"
nvcc -ptx variants/shared_demo.cu -o "$OUT/shared_demo.ptx" ; echo "exit=$?"
grep -v '^//' "$OUT/shared_demo.ptx" | grep -v '^$'

# ---- 次条1：寄存器压力 ----
P "18 reg_hog：ptxas -v（真实寄存器用量）"
nvcc -cubin -arch=sm_75 reg_hog.cu -o "$OUT/reg_hog.cubin" -Xptxas -v ; echo "exit=$?"

P "19 reg_hog：-maxrregcount=32 强制溢出"
nvcc -cubin -arch=sm_75 reg_hog.cu -o "$OUT/reg_hog-r32.cubin" -maxrregcount=32 -Xptxas -v ; echo "exit=$?"

P "20 reg_hog：-maxrregcount=16 更狠的溢出"
nvcc -cubin -arch=sm_75 reg_hog.cu -o "$OUT/reg_hog-r16.cubin" -maxrregcount=16 -Xptxas -v ; echo "exit=$?"

P "21 reg_hog：cuobjdump -res-usage（三种对照）"
for c in reg_hog.cubin reg_hog-r32.cubin reg_hog-r16.cubin; do
  echo "---- $c ----"
  cuobjdump -res-usage "$OUT/$c"
done

P "22 reg_hog 的 PTX：.reg 声明了多少虚拟寄存器"
nvcc -ptx reg_hog.cu -o "$OUT/reg_hog.ptx" ; echo "exit=$?"
grep '^\.reg' "$OUT/reg_hog.ptx"

P "ALL DONE"
