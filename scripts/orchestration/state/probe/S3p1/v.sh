#!/bin/sh
# usage: v.sh <worktree> <outdir> file.c...   compile with DCC_S3P1_VERIFY=<outdir>/counters (appended)
W=$1; O=$2; shift 2
mkdir -p "$O"
for f in "$@"; do
  b=$(basename "$f" .c)
  env DCC_S3P1_VERIFY="$O/$b.cnt" timeout -k 5 120 "$W/dcc" -I"$W" "$f" -o "$O/$b.mac" > "$O/$b.out" 2> "$O/$b.err"
  rc=$?
  echo "$b rc=$rc $(head -c 160 "$O/$b.err" | head -1)"
done
