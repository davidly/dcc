#!/bin/sh
# peep1.sh FILE : compile FILE with both compilers (default), run each root's dccpeep, compare outputs from line 2
N=/home/dave/dcc-wt/s2e8
O=/home/dave/dcc-wt/s2e8-base
F="$1"
W=/home/dave/dcc-plan/probe/S2e8a-cr/work/pp_$$
mkdir -p "$W"
for fl in "" "-fno-narrow"; do
  timeout -k 5 60 $O/dcc -I$O "$F" -o "$W/o.mac" $fl >/dev/null 2>&1 || continue
  timeout -k 5 60 $N/dcc -I$N "$F" -o "$W/n.mac" $fl >/dev/null 2>&1 || { echo "NEWFAIL $F"; continue; }
  sz=$(stat -c %s "$W/o.mac")
  [ "$sz" -gt 16000000 ] && continue
  for pf in "" "-Os" "-Ot" "-closed-program"; do
    timeout -k 5 60 $O/dccpeep $pf "$W/o.mac" "$W/op.mac" >"$W/o.log" 2>&1
    timeout -k 5 60 $N/dccpeep $pf "$W/n.mac" "$W/np.mac" >"$W/n.log" 2>&1
    if ! cmp -s <(grep -v "built with dcc" "$W/op.mac") <(grep -v "built with dcc" "$W/np.mac"); then echo "PEEPDIFF $F fl=$fl pf=$pf"; fi
  done
done
rm -rf "$W"
