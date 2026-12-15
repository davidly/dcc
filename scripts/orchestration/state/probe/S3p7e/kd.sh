#!/bin/sh
# kd.sh <tag> <dcc> [ENV=V ...]: sequential diagnostic dump of the K functions (kapps.txt: "app func"):
# writes <tag>/<app>.mac and <tag>/<app>.k7 (matcher-entry MIR of that function, all calls). Diagnostic only.
here=$(dirname "$(readlink -f "$0")")
tag=$1; dcc=$2; shift 2
out="$here/$tag"; mkdir -p "$out"
cd /home/dave/dcc-wt/s3p7e-base || exit 2
while read -r app fn; do
    env "$@" DCC_S7E_DUMP=1 DCC_MIR_MACHINE_REPORT=1 DCC_MIR_SELECT_REPORT=1 \
        timeout -k 10 120 "$dcc" $DCCFLAGS -I. "tests/$app.c" -o "$out/$app.mac" 2>&1 >/dev/null |
        awk -v fn="$fn" '/^;K7E /{keep = ($2 == "function=" fn)} /^;K7[EIO] /{if (keep) print; next} /accept=|MIR selection/{print}' > "$out/$app-$fn.k7"
done < "${LIST:-$here/kapps.txt}"
echo "kd $tag done"
