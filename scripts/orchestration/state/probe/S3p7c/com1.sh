#!/bin/bash
# com1.sh <abs-file.c> <peep|nopeep> [extra dccmake args]: build with the parent and with P1 (single file), print COM size + cycles of both
f=$1; p=$2; shift 2
W=/home/dave/dcc-plan/probe/S3p7c/w-com1
mkdir -p "$W"
for t in base p1; do
    if [ $t = base ]; then r=/home/dave/dcc-wt/s3p7c-base; else r=${P1TREE:-/home/dave/dcc-wt/s3p7c}; fi
    d="$W/$t"; rm -rf "$d"; mkdir -p "$d/b"
    (cd "$r" && timeout -k 5 300 ./dccmake dcc-input="$f" dcc-output=T dcc-build-dir="$d/b" dcc-peep=$( [ "$p" = peep ] && echo true || echo false ) dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm "$@" > "$d/log" 2>&1) || { echo "$t BUILDFAIL"; tail -3 "$d/log"; continue; }
    com=$(ls "$d"/b/T.com "$d"/b/T.COM "$r"/T.com "$r"/T.COM 2>/dev/null | head -1)
    echo "$t size=$(stat -c %s "$com") $(cd "$d" && timeout -k 5 120 ntvcm -p -s:0 "$com" 2>&1 | tail -n 4 | tr '\n' ' ' | cut -c1-160)"
done
