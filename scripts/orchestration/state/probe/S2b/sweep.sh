#!/bin/bash
# usage: sweep.sh file.c  -> prints "OK names" or "BAD msg"
f=$1; d=$(mktemp -d -p /home/dave/dcc-plan/probe/S2b/out)
o=$(DCC_BIND_AUDIT=1 DCC_BIND_STATS=1 /home/dave/dcc-wt/s2b/dcc "$f" -o $d/x.mac 2>&1)
rm -rf $d
if echo "$o" | grep -q 'bind audit'; then echo "BAD $f $(echo "$o" | grep 'bind audit' | head -1)"; fi
c=$(echo "$o" | grep -o 'S2b.audit_names=[0-9]*' | cut -d= -f2 | paste -sd+ | bc)
echo "NAMES ${c:-0}"
