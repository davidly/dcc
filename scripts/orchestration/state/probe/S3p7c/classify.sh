#!/bin/bash
# classify.sh <listfile> [opts...]: one line per file: rc base/p1 and the first differing stderr line (cmp1.sh does the work)
list=$1; shift
while read -r f; do
    r=$(DIFFN=4 "$(dirname "$0")/cmp1.sh" "$f" "$@" 2>&1 | tr '\n' '|' | cut -c1-330)
    echo "$(basename "$f") $r"
done < "$list"
