#!/usr/bin/env bash
# HiveOS custom miner stats collector for one-wan-miner

API_TIMEOUT=${API_TIMEOUT:-120}
API_PORT=63013
API_URL="http://127.0.0.1:${API_PORT}"

# Read miner API
stats_raw="$(curl --connect-timeout 2 --max-time "$API_TIMEOUT" --silent --noproxy '*' "$API_URL")"
if [[ $? -ne 0 || -z "$stats_raw" ]]; then
  echo >&2 "Failed to read stats from $API_URL"
  echo "null"
  exit 0
fi

# Import GPU temp/fan arrays from Hive env $gpu_stats (if available)
# Hive provides $gpu_stats JSON like: {"devices_khs_array":[...], "fan_spd_array":[...], ...}
temp="[]"
fan="[]"
if [[ -n "${gpu_stats:-}" ]]; then
  temp="$(jq -c '.devices_khs_array // []' <<< "$gpu_stats" 2>/dev/null || echo '[]')"
  fan="$(jq -c '.fan_spd_array // []' <<< "$gpu_stats" 2>/dev/null || echo '[]')"
fi

# Extract common fields
ver="$(jq -r '.version // empty' <<< "$stats_raw")"
uptime="$(jq -r '.uptime_seconds // 0' <<< "$stats_raw")"
bus_numbers="$(jq -r '.devices[].bus_id' <<< "$stats_raw" | jq -sc '.')"

# Determine number of algos
num_algos="$(jq -r '.num_algos // (.algos|length) // 0' <<< "$stats_raw")"
num_algos=${num_algos:-0}

units="hs"

# Helper to get field for algo index
get_algo_field() {
  local idx="$1"; local field="$2"
  jq -r --argjson i "$idx" ".algos[\$i].${field} // empty" <<< "$stats_raw"
}

if [[ "$num_algos" -gt 1 ]]; then
  # Primary algo (index 0)
  algo_name="$(get_algo_field 0 'name')"
  hs_total="$(get_algo_field 0 'total_hashrate')"
  hs_total_khs="$(awk "BEGIN{print (${hs_total:-0})/1000}")"
  ac="$(get_algo_field 0 'total_accepted_shares')"
  inv="$(get_algo_field 0 'total_rejected_shares')"

  # Secondary algo (index 1)
  algo2_name="$(get_algo_field 1 'name')"
  hs2_total="$(get_algo_field 1 'total_hashrate')"
  hs2_total_khs="$(awk "BEGIN{print (${hs2_total:-0})/1000}")"
  ac2="$(get_algo_field 1 'total_accepted_shares')"
  inv2="$(get_algo_field 1 'total_rejected_shares')"

  jq -n \
    --arg total_khs "$hs_total_khs" \
    --arg hs_units "$units" \
    --arg total_khs2 "$hs2_total_khs" \
    --arg hs_units2 "$units" \
    --arg algo "$algo_name" \
    --arg algo2 "$algo2_name" \
    --arg ver "$ver" \
    --argjson uptime "$uptime" \
    --arg ac "$ac" --arg inv "$inv" \
    --arg ac2 "$ac2" --arg inv2 "$inv2" \
    --argjson temp "$temp" \
    --argjson fan "$fan" \
    --argjson bus_numbers "$bus_numbers" \
    '{
      hs: ($total_khs|tonumber),
      hs_units: $hs_units,
      hs2: ($total_khs2|tonumber),
      hs_units2: $hs_units2,
      temp: $temp,
      fan: $fan,
      algo: $algo,
      algo2: $algo2,
      uptime: $uptime,
      ar: [($ac|tonumber), ($inv|tonumber)],
      ar2: [($ac2|tonumber), ($inv2|tonumber)],
      bus_numbers: $bus_numbers,
      ver: $ver
    }'
else
  # Single algo (index 0)
  algo_name="$(get_algo_field 0 'name')"
  hs_total="$(get_algo_field 0 'total_hashrate')"
  hs_total_khs="$(awk "BEGIN{print (${hs_total:-0})/1000}")"
  ac="$(get_algo_field 0 'total_accepted_shares')"
  inv="$(get_algo_field 0 'total_rejected_shares')"

  jq -n \
    --arg total_khs "$hs_total_khs" \
    --arg hs_units "$units" \
    --arg algo "$algo_name" \
    --arg ver "$ver" \
    --argjson uptime "$uptime" \
    --arg ac "$ac" --arg inv "$inv" \
    --argjson temp "$temp" \
    --argjson fan "$fan" \
    --argjson bus_numbers "$bus_numbers" \
    '{
      hs: ($total_khs|tonumber),
      hs_units: $hs_units,
      temp: $temp,
      fan: $fan,
      algo: $algo,
      uptime: $uptime,
      ar: [($ac|tonumber), ($inv|tonumber)],
      bus_numbers: $bus_numbers,
      ver: $ver
    }'
fi