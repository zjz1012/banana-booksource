#!/bin/sh
# BananaOS port entry. This directory is the whole app; it does not live in the BananaOS tree.
DIR=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
MEM_KB=$(awk '/^MemTotal:/ {print $2; exit}' /proc/meminfo 2>/dev/null)
MODEL=""
COMPAT=""
if [ -r /proc/device-tree/model ]; then
  MODEL=$(tr '\0' ' ' < /proc/device-tree/model)
fi
if [ -r /proc/device-tree/compatible ]; then
  COMPAT=$(tr '\0' ' ' < /proc/device-tree/compatible)
fi
export BBS_MEM_KB="${BBS_MEM_KB:-$MEM_KB}"
export BBS_MODEL="${BBS_MODEL:-$MODEL}"
export BBS_COMPATIBLE="${BBS_COMPATIBLE:-$COMPAT}"
exec "$DIR/banana-booksource" "$@"
