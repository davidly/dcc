#!/bin/sh
# gab.sh: G-function ablation. For each "app func" of gapps.txt prints the function's asm line count on the
# parent, the flip, and the flip with the recorded parent MIR view (tables g0 full, g1 without object tags,
# g2 without operand typing), all applied from the first matcher entry on (DCC_S7E_KEEPALL). Diagnostic only.
here=$(dirname "$(readlink -f "$0")")
dcc=/home/dave/dcc-wt/s3p7e-proto/dcc
out="$here/gab"; mkdir -p "$out"
cd /home/dave/dcc-wt/s3p7e-base || exit 2
cnt() { awk -v fn="$2" '/; static function /{on=($4==fn)} /^;@dcc.lto begin /{on=($3=="_" fn)} on && /^\t/{c++} /^;@dcc.lto end/{on=0} END{print c+0}' "$1"; }
while read -r app fn; do
    line="$app $fn p=$(cnt "$here/gp/$app.mac" "$fn") f=$(cnt "$here/gf/$app.mac" "$fn")"
    for t in g0 g1 g2; do
        DCC_S7E_TABLE=$t DCC_S7E_KEEPALL=1 timeout -k 10 120 "$dcc" -I. "tests/$app.c" -o "$out/$app-$t.mac" 2>/dev/null
        line="$line $t=$(cnt "$out/$app-$t.mac" "$fn")"
    done
    echo "$line"
done < "$here/gapps.txt"
