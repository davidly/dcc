#!/bin/sh
# fat.sh WT DIR: programs that end in a fatal error (their stats line is never printed)
cd "$1"; ls "$2"/*.c | xargs -P 14 -I{} sh -c './dcc "$1" -o /tmp/claude-1001/s/660053583297/scratchpad/$(basename $1).fm 2>&1 | grep -m1 fatal | sed "s|^|$(basename $1) |"' _ {} | awk '{f=$1;$1="";k[$0]++;e[$0]=f} END{for(i in k)print k[i],i,e[i]}'; rm -f /tmp/claude-1001/s/660053583297/scratchpad/*.fm
