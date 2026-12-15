#!/bin/sh
# sites.sh <tree> <app> <fn> <nsites> [all]: for each single-site mask (or every nonzero subset with `all`), compile
# tests/<app>.c with DCC_S7H_FN=<fn> DCC_S7H_SITE=<mask> and print the pass-11 decision for <fn>. Scratch probe only.
here=$(dirname "$(readlink -f "$0")")
t=$1; app=$2; fn=$3; n=$4; mode=${5:-single}
full=$(( (1 << n) - 1 ))
m=1
while [ $m -le $full ]; do
    if [ "$mode" = all ] || [ $(( m & (m - 1) )) -eq 0 ]; then
        sh "$here/rep.sh" "$t" "$app" DCC_S7H_FN=$fn DCC_S7H_SITE=$m >/dev/null
        d=$(grep "conversion-fold function=$fn " "$here/r/$(basename "$t")-$app.rep" | sed 's/.*result=//')
        echo "$fn mask=$m $d"
    fi
    m=$((m + 1))
done
