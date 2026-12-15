#!/bin/sh
# gab2.sh: G-function ablation in the perf configuration (-fstack-check -ffloatio -flongio, as dccmake/runall).
# For each "app func" of gapps.txt prints the function's asm line count on the parent (s3p7e-base), the flip
# (s3p7e-flip), and the flip with the recorded parent MIR applied from the first matcher entry on
# (DCC_S7E_KEEPALL): table g0 = parent MIR exactly, g1 = parent MIR but every dropped typed insn kept as an
# in-place nop (the P2 representation of a folded conversion). Diagnostic only.
here=$(dirname "$(readlink -f "$0")")
F="-fstack-check -ffloatio -flongio"
out="$here/gab2"; mkdir -p "$out"
cd /home/dave/dcc-wt/s3p7e-base || exit 2
cnt() { awk -v fn="$2" '/; static function /{on=($4==fn)} /^;@dcc.lto begin /{on=($3=="_" fn)} on && /^\t/{c++} /^;@dcc.lto end/{on=0} END{print c+0}' "$1"; }
while read -r app fn; do
    timeout -k 10 120 ./dcc $F -I. "tests/$app.c" -o "$out/$app-p.mac" 2>/dev/null
    timeout -k 10 120 /home/dave/dcc-wt/s3p7e-flip/dcc $F -I. "tests/$app.c" -o "$out/$app-f.mac" 2>/dev/null
    line="$app $fn p=$(cnt "$out/$app-p.mac" "$fn") f=$(cnt "$out/$app-f.mac" "$fn")"
    for t in g0 g1; do
        DCC_S7E_TABLE=$t DCC_S7E_KEEPALL=1 timeout -k 10 120 /home/dave/dcc-wt/s3p7e-proto/dcc $F -I. "tests/$app.c" -o "$out/$app-$t.mac" 2>/dev/null
        line="$line $t=$(cnt "$out/$app-$t.mac" "$fn")"
    done
    echo "$line"
done < "$here/gapps.txt"
