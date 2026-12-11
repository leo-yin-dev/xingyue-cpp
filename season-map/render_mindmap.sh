#!/usr/bin/env bash
# 重新渲染 22 讲思维导图：mindmap.html -> ai-infra-map.png（1000x1250 逻辑画布，3x = 3000x3750）
# 用法：./render_mindmap.sh
set -euo pipefail
cd "$(dirname "$0")"

CHROME="${CHROME:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}"
"$CHROME" --headless --disable-gpu --hide-scrollbars \
  --window-size=1000,1250 --force-device-scale-factor=3 \
  --screenshot="$PWD/ai-infra-map.png" \
  "file://$PWD/mindmap.html"

# 同步到 vault 的插图目录（本机路径；换机器时用 VAULT=... 覆盖，或跳过）
VAULT="${VAULT:-/Users/qt/Desktop/公众号/插图/第二季/00-intro}"
if [ -d "$VAULT" ]; then
  cp ai-infra-map.png "$VAULT/ai-infra-map.png"
fi

python3 - <<'PY'
from PIL import Image
im = Image.open("ai-infra-map.png")
print("ai-infra-map.png", im.size)
PY
