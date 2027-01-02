#!/bin/bash
set -e

# Cloud vision API key (used by ccme-camera). Export it before running:
#   export CCME_AI_API_KEY="..."       # or DEEPSEEK_API_KEY for DeepSeek
# If this script is launched with sudo, use `sudo -E` to preserve the variable.
# Optional overrides: CCME_AI_API_URL, CCME_AI_MODEL, CCME_AI_PROMPT.
# Debug only: export CCME_SKIP_AI_CHECK=y to skip AI dissolution detection.

BIN_DIR="${HOME}/.local/bin"
LOG_DIR="${HOME}/.log/ccme"
export CCME_CONFIG_PATH="${HOME}/.config/ccme/ccme.json"

# libFMC4030_2009_1.so is installed under <prefix>/lib/ccme-dispenser.
export LD_LIBRARY_PATH="${HOME}/.local/lib/ccme-dispenser:${LD_LIBRARY_PATH:-}"

mkdir -p "$LOG_DIR"

echo "Starting CCME Dispenser services..."

declare -A SVC_BIN=(
    [pump]="ccme-pump"
    [stirrer]="ccme-stirrer"
    [camera]="ccme-camera"
    [fmc]="ccme-fmc"
    [web]="ccme-web"
    [orchestrator]="ccme-dispenser"
)

declare -A SVC_PRI=(
    [pump]="sudo sh -c"
    [stirrer]="sudo sh -c"
    [camera]="sh -c"
    [fmc]="sh -c"
    [web]="sh -c"
    [orchestrator]="sh -c"
)

sudo ${BIN_DIR}/start-ip.sh || echo "ip already set"
nohup sudo ${BIN_DIR}/gstreamer-stream.sh > "${LOG_DIR}/gstreamer.log" 2>&1 &

sleep 3

for svc in pump stirrer camera fmc web orchestrator; do
    binary="${BIN_DIR}/${SVC_BIN[$svc]}"
    if [ ! -f "$binary" ]; then
        echo "ERROR: $binary not found"
        exit 1
    fi
    echo "Starting ${binary}..."
    ${SVC_PRI[$svc]} "$binary" > "${LOG_DIR}/${svc}.log" 2>&1 &
    echo "  PID: $!"
done

echo "All services started. Logs in ${LOG_DIR}/"
echo "Press Ctrl+C to stop all services."

trap 'echo "Stopping..."; kill -9 $(jobs -p) 2>/dev/null; exit 0' INT TERM

wait
