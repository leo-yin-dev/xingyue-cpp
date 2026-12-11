#!/bin/bash
# check_env.sh — 一屏看清「驱动 / 工具链 / 运行时」三层各就位了没有
echo "== OS =="
uname -srm
echo "== GPU 硬件 =="
lspci 2>/dev/null | grep -i nvidia || echo "(no NVIDIA PCI device)"
echo "== 设备节点 =="
ls /dev/nvidia* 2>/dev/null || echo "(no /dev/nvidia*)"
echo "== 驱动 =="
cat /proc/driver/nvidia/version 2>/dev/null || echo "(no nvidia kernel driver)"
command -v nvidia-smi || echo "(nvidia-smi not found)"
echo "== 工具链 =="
if command -v nvcc >/dev/null; then nvcc --version | tail -2; else echo "(nvcc not found)"; fi
echo "== 库 =="
ldconfig -p 2>/dev/null | grep -E "libcuda\.so|libcudart\.so" || echo "(neither libcuda nor libcudart)"
