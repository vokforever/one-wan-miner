#!/usr/bin/env bash
# HiveOS h-run for qubitcoin miner

set -euo pipefail

BASE_DIR="/hive/miners/qubitcoin"
VER="0.0.5"
VER_DIR="${BASE_DIR}/${VER}"
LOG_DIR="/var/log/miner/qubitcoin"
RUN_DIR="/var/run/qubitcoin"

mkdir -p "${LOG_DIR}" "${RUN_DIR}"

# Ensure we're in versioned directory when Hive copies this tree
cd "${VER_DIR}" 2>/dev/null || true

# Load/prepare config to build args
if [ -f "${BASE_DIR}/h-config.sh" ]; then
  . "${BASE_DIR}/h-config.sh"
elif [ -f "./h-config.sh" ]; then
  . "./h-config.sh"
fi

ARGS_FILE="${RUN_DIR}/args"
ARGS="$(cat "${ARGS_FILE}" 2>/dev/null || true)"

# Unpack Linux payload if present next to scripts
if [ -f "${VER_DIR}/qubitcoin-miner-linux.tar.gz" ]; then
  rm -rf "${VER_DIR}/bin"
  mkdir -p "${VER_DIR}/bin"
  tar -xzf "${VER_DIR}/qubitcoin-miner-linux.tar.gz" -C "${VER_DIR}/bin"
fi

# Detect binary path: either directly in bin/ or nested after tar extraction
BIN_CANDIDATES=(
  "${VER_DIR}/bin/qubitcoin-miner"
  "${VER_DIR}/bin/qubitcoin-miner/qubitcoin-miner"
)
BIN=""
for c in "${BIN_CANDIDATES[@]}"; do
  if [ -x "$c" ]; then
    BIN="$c"
    break
  fi
  if [ -f "$c" ]; then
    chmod +x "$c"
    BIN="$c"
    break
  fi
done

if [ -z "$BIN" ]; then
  echo "qubitcoin: miner binary not found in ${VER_DIR}/bin" | tee -a "${LOG_DIR}/miner.log"
  exit 1
fi

export CUDA_DEVICE_ORDER=PCI_BUS_ID
export LD_LIBRARY_PATH="/hive/lib:${VER_DIR}/lib:${LD_LIBRARY_PATH:-}"

# Run miner with line-buffered output into Hive log
exec stdbuf -oL -eL "$BIN" $ARGS 2>&1 | tee -a "${LOG_DIR}/miner.log"