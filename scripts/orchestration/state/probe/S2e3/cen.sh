#!/bin/sh
# usage: cen.sh <dcc-dir> <file.c> : prints M1/S2e3/S2c2 stats
DCC_BIND_STATS=1 "$1/dcc" -stack 4096 -I . -I "$(dirname "$2")" "$2" -o "${3:-/dev/null}" 2>&1 >/dev/null | grep -E "M1\.(alias_noted|rewrite)|S2e3|S2c2\.(id|double)"
