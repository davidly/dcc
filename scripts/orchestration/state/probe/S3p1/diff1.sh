#!/bin/sh
# usage: diff1.sh <cur> <base> <outdir> <opts-or-"-"> file.c...
# compiles each file with base (env unset) and cur (DCC_S3P1_VERIFY=1); prints DIFF lines and a final tally
C=$1; B=$2; O=$3; opt=$4; shift 4
[ "$opt" = "-" ] && opt=""
mkdir -p "$O"
for f in "$@"; do
  n=$(echo "$f" | tr '/' '_')
  timeout -k 5 120 "$B/dcc" -I"$B" $opt "$f" -o "$O/$n.b.mac" > "$O/$n.b.out" 2> "$O/$n.b.err"; echo $? > "$O/$n.b.rc"
  env DCC_S3P1_VERIFY=1 timeout -k 5 120 "$C/dcc" -I"$C" $opt "$f" -o "$O/$n.c.mac" > "$O/$n.c.out" 2> "$O/$n.c.err"; echo $? > "$O/$n.c.rc"
  ok=1
  for e in out err rc; do cmp -s "$O/$n.b.$e" "$O/$n.c.$e" || { echo "DIFF $f $e"; ok=0; }; done
  if [ -f "$O/$n.b.mac" ] || [ -f "$O/$n.c.mac" ]; then
    [ "$(tail -n +2 "$O/$n.b.mac" | md5sum)" = "$(tail -n +2 "$O/$n.c.mac" | md5sum)" ] || { echo "DIFF $f mac"; ok=0; }
  fi
  [ $ok = 1 ] && rm -f "$O/$n.b."* "$O/$n.c."*
  echo "DONE $f"
done
