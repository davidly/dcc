#!/bin/sh
# stats.sh WT DIR: total each formerly-zero key over DIR in three configs, and count compile failures
KEYS='M10[^ ]*|D\.compound[^ ]*|A4\.lv[^ ]*|M2\.retype_unary|M4\.member_op[^ ]*|M5\.index_ind[^ ]*|M5\.index_load[^ ]*|M6\.cond[^ ]*|M6\.wid[^ ]*|OM\.hider_i[^ ]*|OM\.long[^ ]*|OM\.range[^ ]*|P5\.rew[^ ]*|A9\.names_overflow_may[^ ]*'
T=$(mktemp -d); trap "rm -rf $T" EXIT; cd "$1"
for o in "" -fno-narrow -fstack-check; do ls "$2"/*.c | xargs -P 8 -I{} sh -c 'DCC_BIND_STATS=1 ./dcc '"$o"' "$1" -o '"$T"'/$(basename "$1").mac 2>&1 | sed "s|^|$(basename $1) |"; ' _ {}; done > "$T/log"
grep -oE "^[^ ]+ |($KEYS)=" "$T/log" | awk '/=$/{print f, $0} {if(!/=$/) f=$1}' | sort | uniq -c | awk '{k[$3]++; e[$3]=$2} END{for(i in k) print i, k[i], e[i]}'
echo "errors: $(grep -c 'error DCC' "$T/log")"; grep 'error DCC' "$T/log" | sed 's/.*error DCC/DCC/' | sort | uniq -c | sort -rn | head -5
