#!/bin/sh
# stats.sh WT DIR: total each formerly-zero key over DIR in three configs, and count compile failures
KEYS='M5\.pointer_off[^ ]*|M4\.infer[^ ]*|M6\.refresh[^ ]*|M6\.scoped[^ ]*|M2\.unary[^ ]*'
T=$(mktemp -d); trap "rm -rf $T" EXIT; cd "$1"
for o in "" -fno-narrow -fstack-check; do ls "$2"/*.c | xargs -P 8 -I{} sh -c 'DCC_BIND_STATS=1 ./dcc '"$o"' "$1" -o '"$T"'/$(basename "$1").mac 2>&1 | sed "s|^|$(basename $1) |"; ' _ {}; done > "$T/log"
grep -oE "^[^ ]+ |($KEYS)=" "$T/log" | awk '/=$/{print f, $0} {if(!/=$/) f=$1}' | sort | uniq -c | awk '{k[$3]++; e[$3]=$2} END{for(i in k) print i, k[i], e[i]}'
echo "errors: $(grep -c 'error DCC' "$T/log")"; grep 'error DCC' "$T/log" | sed 's/.*error DCC/DCC/' | sort | uniq -c | sort -rn | head -5
