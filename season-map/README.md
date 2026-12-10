# season-map：第二季导览篇的三张图与课程表

配套第二季第 0 讲《AI Infra 是什么？一张图看懂模型从文件到 token 的旅程》。

## 内容

| 文件 | 说明 |
|---|---|
| ai-infra-map.png | AI Infra 全景思维导图（六个分支对应六块内容） |
| request-lifecycle.png | 一个请求的完整生命周期（六步 + 四块内存条） |
| jobs-map.png | 三类岗位的技能矩阵 |
| gen_diagrams.py | 三张图的生成脚本（PIL，深色科技风，与封面同族） |
| courses.md | 第二季 23 讲课表（讲号/日期/标题/仓库目录） |

## 重新生成图

```bash
python3 gen_diagrams.py
```

依赖 Python 3 + Pillow；字体路径在脚本顶部（macOS 的 Hiragino Sans GB / Menlo），Linux 上换成 Noto Sans CJK 即可。

## 说明

图里的所有数字（134–145 t/s、38–43 t/s、463 MiB、12KB/token、384 MiB）都来自第 1、2 讲在同一台 4 核无 GPU 机器上的实测，不引网络图片。
