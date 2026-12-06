#!/usr/bin/env bash
# bench.sh — run the thread-per-connection echo server at 1/10/100/1000 conns.
set -euo pipefail
cd "$(dirname "$0")"

PORT="${PORT:-9107}"
DURATION="${DURATION:-2}"
SIZE="${SIZE:-64}"
OUT="${OUT:-bench-results}"
mkdir -p "$OUT"

for N in 1 10 100 1000; do
    LOG="$OUT/server-$N.log"
    ./blocking_echo --port "$PORT" --mode thread >"$LOG" 2>&1 &
    PID=$!
    for _ in $(seq 1 100); do
        if grep -q '^READY' "$LOG"; then break; fi
        sleep 0.05
    done

    echo "===== conns=$N ====="
    ./slow_client bench --port "$PORT" --conns "$N" --seconds "$DURATION" --size "$SIZE" \
        | tee "$OUT/client-$N.log"

    kill -TERM "$PID" 2>/dev/null || true
    wait "$PID" 2>/dev/null || true
    grep '^STATS' "$LOG" | tail -1 | tee "$OUT/stats-$N.log"
    sleep 0.5
done

echo "results in $OUT"
