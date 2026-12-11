# season-map：第二季导览篇的三张图、课程表与内存账速算器

配套第二季第 0 讲《AI Infra 不训练模型：一个 0.5B 模型从文件到 token，要算 4 笔内存账》。

## 内容

| 文件 | 说明 |
|---|---|
| ai-infra-map.png | AI Infra 全景思维导图（六个分支对应六块内容） |
| request-lifecycle.png | 一个请求的完整生命周期（六步 + 四块内存条） |
| jobs-map.png | 三类岗位的技能矩阵 |
| gen_diagrams.py | 三张图的生成脚本（PIL，深色科技风，与封面同族） |
| courses.md | 第二季 23 讲课表（讲号/日期/标题/仓库目录） |
| kv_bill.py | 四块内存账速算器（零依赖；权重 + KV + 计算缓冲 + 运行时 → 合计） |

## 重新生成图

```bash
python3 gen_diagrams.py
```

依赖 Python 3 + Pillow；字体路径在脚本顶部（macOS 的 Hiragino Sans GB / Menlo），Linux 上换成 Noto Sans CJK 即可。

## 说明

图里的所有数字（134–145 t/s、38–43 t/s、463 MiB、12KB/token、384 MiB）都来自第 1、2 讲在同一台 4 核无 GPU 机器上的实测，不引网络图片。

## 内存账速算器

```bash
python3 kv_bill.py --weights 463 --ctx 32768 --kv-kb 12
```

输出（与导览篇正文一致）：

```text
weights           463 MiB
kv cache          384 MiB   (12 KB/token x 32768 tokens)
compute + rt      111 MiB   (69 compute + 42 runtime)
total             958 MiB
+1K ctx          12.0 MiB   (KV only)
```

`--kv-kb` 按模型重算：`2 × 层数 × KV 头数 × head_dim × 2B ÷ 1024`（Qwen2.5-0.5B 是 2 组 KV，12 KB/token）。
