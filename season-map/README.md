# season-map：第二季导览篇的三张图、课程表与内存账速算器

配套第二季第 0 讲《文件才 469MiB，进程却占 958MiB：跑大模型的内存都花哪了？》。

## 内容

| 文件 | 说明 |
|---|---|
| ai-infra-map.png | 22 讲思维导图：中心节点 + 四段分支（第 1–7 / 8–15 / 16–18 / 19–22 讲与关键词），3000×3750 |
| mindmap.html | 思维导图源文件（1000×1250 逻辑画布，HTML + CSS + SVG） |
| render_mindmap.sh | 用 headless Chrome 3x 截图把 mindmap.html 渲染成 ai-infra-map.png，并同步到 vault |
| request-lifecycle.png | 一个请求的六步（极简风） |
| jobs-map.png | 三类岗位与对应讲号（极简风） |
| gen_diagrams.py | 后两张图的生成脚本（PIL；纯色底、无网格、最小字号 24px） |
| courses.md | 第二季 23 讲课表（讲号/日期/标题/仓库目录） |
| kv_bill.cpp | 四块内存账速算器（C++17，零依赖；权重 + KV + 计算缓冲 + 运行时 → 合计） |

## 重新生成图

```bash
# 思维导图：改 mindmap.html 后重截图（1000x1250 逻辑画布，3x = 3000x3750）
./render_mindmap.sh

# 请求六步 / 三类岗位：PIL 生成
python3 gen_diagrams.py
```

思维导图依赖 Chrome（路径可用 `CHROME=` 覆盖）；PIL 脚本依赖 Python 3 + Pillow，字体路径在脚本顶部（macOS 的 Hiragino Sans GB / Menlo），Linux 上换成 Noto Sans CJK 即可。图只在本机生成，读者不需要运行这些脚本。

## 说明

图里的所有数字（134–145 t/s、38–43 t/s、463 MiB、12KB/token、384 MiB）都来自第 1、2 讲在同一台 4 核无 GPU 机器上的实测，不引网络图片。

## 内存账速算器（C++）

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror kv_bill.cpp -o kv_bill
./kv_bill --weights 463 --ctx 32768 --kv-kb 12
```

输出（与导览篇正文一致，已与旧 Python 版逐字节核对）：

```text
weights           463 MiB
kv cache          384 MiB   (12 KB/token x 32768 tokens)
compute + rt      111 MiB   (69 compute + 42 runtime)
total             958 MiB
+1K ctx          12.0 MiB   (KV only)
```

`--kv-kb` 按模型重算：`2 × 层数 × KV 头数 × head_dim × 2B ÷ 1024`（Qwen2.5-0.5B 是 2 组 KV，12 KB/token）。
