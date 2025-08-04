#!/usr/bin/env bash
# HiveOS h-config for qubitcoin miner

set -euo pipefail

# Load rig config if present
if [ -f /hive-config/rig.conf ]; then
  . /hive-config/rig.conf
fi

# Defaults; Hive UI can override via CUSTOM_ARGS, WALLET, WORKER_NAME, POOL_URL
CUSTOM_ARGS="${CUSTOM_ARGS:-""}"
WALLET="${WALLET:-""}"
WORKER_NAME="${WORKER_NAME:-$HOSTNAME}"
POOL_URL="${POOL_URL:-""}"

# CUDA env
export CUDA_DEVICE_ORDER=PCI_BUS_ID
export LD_LIBRARY_PATH="/hive/lib:/hive/miners/qubitcoin/0.0.5/lib:${LD_LIBRARY_PATH:-}"

# Compose extra options to pass to miner (adjust flags to your CLI)
EXTRA_OPTS=""
[ -n "$WALLET" ] && EXTRA_OPTS+=" --wallet $WALLET"
[ -n "$WORKER_NAME" ] && EXTRA_OPTS+=" --worker $WORKER_NAME"
[ -n "$POOL_URL" ] && EXTRA_OPTS+=" --pool $POOL_URL"

FINAL_ARGS="${CUSTOM_ARGS} ${EXTRA_OPTS}"

mkdir -p /var/run/qubitcoin
echo "${FINAL_ARGS}" > /var/run/qubitcoin/args