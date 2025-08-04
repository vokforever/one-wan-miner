#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"
. ./h-manifest.conf

# Ensure miner binary is executable
chmod +x ./one-wan-miner || true

# Ensure config exists
if [[ ! -f "./${CUSTOM_NAME}.conf" ]]; then
  echo "Config ./${CUSTOM_NAME}.conf not found. Aborting."
  exit 1
fi

# Create log directory if needed
mkdir -p "$(dirname "$CUSTOM_LOG_BASENAME")"

# Run miner with config, API port, and log file
exec ./one-wan-miner $(< "./${CUSTOM_NAME}.conf") --api-port="${CUSTOM_API_PORT}" --log-file="${CUSTOM_LOG_BASENAME}.log"