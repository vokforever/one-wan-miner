#!/usr/bin/env bash
# HiveOS stats integration stub for QubitCoin Miner
# Queries the local API and formats JSON for HiveOS.

API_URL="${API_URL:-http://127.0.0.1:3001}"
STATS="$(curl -s --max-time 2 "$API_URL" 2>/dev/null)"

if [ -z "$STATS" ]; then
  echo "ERROR: miner API not reachable"
  exit 1
fi

if command -v jq &>/dev/null; then
  TOTAL_HASHRATE="$(echo "$STATS" | jq -r '.hashrate_total_khs // 0')"
  SHARES_OK="$(echo "$STATS" | jq -r '.shares_accepted // 0')"
  UPTIME="$(echo "$STATS" | jq -r '.uptime_s // 0')"
  GPU_HS="$(echo "$STATS" | jq -r '.gpus[].hashrate_khs' 2>/dev/null | tr '\n' ',' | sed 's/,$//')"
  GPU_TEMP="$(echo "$STATS" | jq -r '.gpus[].temperature_c' 2>/dev/null | tr '\n' ',' | sed 's/,$//')"

  cat <<EOF
{
  "hs": [${GPU_HS}],
  "hs_units": "kh/s",
  "temp": [${GPU_TEMP}],
  "fan": [],
  "uptime": ${UPTIME},
  "algo": "qhash",
  "total_hashrate": ${TOTAL_HASHRATE},
  "accepted_shares": ${SHARES_OK},
  "version": "1.0.0"
}
EOF
else
  # Fallback naive parsing if jq missing (best effort)
  TOTAL_HASHRATE="$(echo "$STATS" | sed -n 's/.*"hashrate_total_khs"[[:space:]]*:[[:space:]]*\([0-9.]*\).*/\1/p' | head -n1)"
  SHARES_OK="$(echo "$STATS" | sed -n 's/.*"shares_accepted"[[:space:]]*:[[:space:]]*\([0-9]*\).*/\1/p' | head -n1)"
  UPTIME="$(echo "$STATS" | sed -n 's/.*"uptime_s"[[:space:]]*:[[:space:]]*\([0-9]*\).*/\1/p' | head -n1)"
  echo "{\"hs\": [], \"hs_units\": \"kh/s\", \"temp\": [], \"fan\": [], \"uptime\": ${UPTIME:-0}, \"algo\": \"qhash\", \"total_hashrate\": ${TOTAL_HASHRATE:-0}, \"accepted_shares\": ${SHARES_OK:-0}, \"version\": \"1.0.0\"}"
fi