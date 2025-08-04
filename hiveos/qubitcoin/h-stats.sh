#!/usr/bin/env bash
# HiveOS h-stats for qubitcoin miner
# Returns minimal JSON. Improve by querying miner API if available.

set -euo pipefail

LOG_DIR="/var/log/miner/qubitcoin"
API_URL="http://127.0.0.1:4058/stats"

# Try miner HTTP API first
if command -v curl >/dev/null 2>&1; then
  if JSON=$(curl -s --max-time 2 "$API_URL"); then
    if [ -n "$JSON" ]; then
      echo "$JSON"
      exit 0
    fi
  fi
fi

# Fallback: parse last known hashrate from log if present (very naive)
HS=""
if [ -f "${LOG_DIR}/miner.log" ]; then
  # Example: "hashrate: 123.45 H/s" — adjust grep/awk to your miner's log format
  HS=$(tac "${LOG_DIR}/miner.log" 2>/dev/null | grep -m1 -Eo '[0-9]+(\.[0-9]+)?\s*[kMG]?H/s' || true)
fi

# Build minimal JSON per Hive expectations
# hs: array of per-GPU speeds (we only provide a flat array if unknown)
# uptime: seconds since start (unknown here, set 0 unless API provides)
# algo: name of algorithm
# ver: miner version
if [ -n "$HS" ]; then
  echo "{\"hs\":[\"$HS\"],\"uptime\":0,\"algo\":\"QHASH\",\"ver\":\"0.0.5\"}"
else
  echo "{\"hs\":[],\"uptime\":0,\"algo\":\"QHASH\",\"ver\":\"0.0.5\"}"
fi