#!/usr/bin/env bash
# MMPOS agent stats script for one-wan-miner
# Outputs a compact JSON understood by MMPOS agent.

cd "$(dirname "$0")"
API_TIMEOUT=${API_TIMEOUT:-120}
API_PORT=63013
API_URL="http://127.0.0.1:${API_PORT}"

stats_raw="$(curl --connect-timeout 2 --max-time "$API_TIMEOUT" --silent --noproxy '*' "$API_URL")"
if [[ $? -ne 0 || -z "$stats_raw" ]]; then
  echo "null"
  exit 0
fi

miner_name="$(jq -c -r '.name // "one-wan-miner"' <<< "$stats_raw")"
miner_version="$(jq -c -r '.version // ""' <<< "$stats_raw")"

# Collect bus ids
busid="$(jq -r '.devices[].bus_id' <<< "$stats_raw" | jq -sc '.')"

# Collect per-algo totals (array)
hash_arr="$(jq -c '[.algos[].total_hashrate] // []' <<< "$stats_raw")"
# Convert to kH/s assuming H/s input
hash_khs="$(jq -c '[.algos[].total_hashrate // 0 | tonumber / 1000] // []' <<< "$stats_raw")"

# Total accepted/rejected across all algos
ac_total="$(jq -r '[.algos[].total_accepted_shares // 0 | tonumber] | add // 0' <<< "$stats_raw")"
inv_total="$(jq -r '[.algos[].total_rejected_shares // 0 | tonumber] | add // 0' <<< "$stats_raw")"

units="khs"

jq -n \
  --argjson busid "$busid" \
  --argjson hash "$hash_khs" \
  --arg units "$units" \
  --arg miner_version "$miner_version" \
  --arg miner_name "$miner_name" \
  --arg ac "$ac_total" \
  --arg inv "$inv_total" \
  '{
    busid: $busid,
    hash: $hash,
    units: $units,
    ar: [($ac|tonumber), ($inv|tonumber)],
    miner_version: $miner_version,
    miner_name: $miner_name
  }'