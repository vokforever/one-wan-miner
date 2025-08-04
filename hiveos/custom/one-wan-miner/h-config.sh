#!/usr/bin/env bash
# This code is included in /hive/bin/custom function

# Required Flight Sheet fields
[[ -z $CUSTOM_TEMPLATE ]] && echo -e "${YELLOW}CUSTOM_TEMPLATE is empty${NOCOLOR}" && return 1
[[ -z $CUSTOM_URL ]] && echo -e "${YELLOW}CUSTOM_URL is empty${NOCOLOR}" && return 1

# Build miner CLI config
conf="--algo=${CUSTOM_ALGO} --wallet=${CUSTOM_TEMPLATE} --pool=${CUSTOM_URL}"
[[ -n ${CUSTOM_PASS} ]] && conf+=" --pass ${CUSTOM_PASS}"
[[ -n ${CUSTOM_USER_CONFIG} ]] && conf+=" ${CUSTOM_USER_CONFIG}"

# Write to config file
[[ -z $CUSTOM_CONFIG_FILENAME ]] && echo -e "${RED}No CUSTOM_CONFIG_FILENAME is set${NOCOLOR}" && return 1
echo "$conf" > "$CUSTOM_CONFIG_FILENAME"