#!/bin/sh
# Optional bridge to laptop AI suspect voice server at 192.168.15.201:8765
SIDX="$1"
PGM="$2"
curl -s -m 4 --data-binary "@${PGM}" "http://192.168.15.201:8765/ask?suspect=${SIDX}" 2>/dev/null
