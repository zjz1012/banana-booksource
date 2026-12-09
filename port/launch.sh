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
if [ -z "$BBS_IME_DICT" ]; then
  for dict in /data/banana/ime.dict /data/pinyin-loader/ime.dict /usr/share/banana/ime.dict; do
    if [ -r "$dict" ]; then
      export BBS_IME_DICT="$dict"
      break
    fi
  done
fi
mkdir -p /data/banana-booksource 2>/dev/null || true
if [ "$#" -eq 0 ]; then
  "$DIR/banana-booksource" tier
  echo
  echo "书库: /data/banana-booksource/library.json"
  echo "示例: $DIR/banana-booksource library init /data/banana-booksource/library.json"
  echo
  echo "按回车退出"
  read _unused </dev/tty 2>/dev/null || sleep 8
  exit 0
fi
exec "$DIR/banana-booksource" "$@"
