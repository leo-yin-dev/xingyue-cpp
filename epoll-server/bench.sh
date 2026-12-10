#!/usr/bin/env bash
# bench.sh — 10k idle + 100 active connections: epoll vs poll baseline.
set -euo pipefail
cd "$(dirname "$0")"

CXX="${CXX:-g++}"
IDLE="${IDLE:-10000}"
ACTIVE="${ACTIVE:-100}"
DURATION="${DURATION:-5}"

"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror epoll_echo.cpp -o epoll_echo
"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror conn_stress.cpp -o conn_stress
"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror ../select-poll/poll_echo.cpp -o poll_echo

run_case() {
    local name="$1"
    local bin="$2"
    local port="$3"
    "$bin" --port "$port" >"${name}.log" 2>&1 &
    local pid=$!
    for _ in $(seq 1 100); do
        if grep -q '^READY' "${name}.log"; then break; fi
        sleep 0.05
    done

    local before
    before=$(awk '{print $14 + $15}' "/proc/$pid/stat")
    local start
    start=$(date +%s%N)
    ./conn_stress --port "$port" --idle "$IDLE" --active "$ACTIVE" \
        --seconds "$DURATION" | tee "${name}.stress"
    local end
    end=$(date +%s%N)
    local after
    after=$(awk '{print $14 + $15}' "/proc/$pid/stat")

    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    grep '^STATS' "${name}.log" | tail -1 || true

    awk -v b="$before" -v a="$after" -v hz="$(getconf CLK_TCK)" \
        -v ns="$((end - start))" \
        'BEGIN { printf "CPU %s: %.1f%% (ticks=%d, %.2fs)\n", "'"$name"'", \
                 (a - b) / hz / (ns / 1e9) * 100, a - b, ns / 1e9 }'
    sleep 0.5
}

echo "idle=$IDLE active=$ACTIVE duration=${DURATION}s"
run_case epoll ./epoll_echo 9610
run_case poll ./poll_echo 9611
