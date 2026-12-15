#!/bin/bash
# dbg1.sh FILE.c : build with dccmake -g and -gline via both roots; compare .DBG/.MAC/.COM (skip version line)
F="$1"
B=/home/dave/dcc-plan/probe/S2e8a-cr/dbg
N=/home/dave/dcc-wt/s2e8
O=/home/dave/dcc-wt/s2e8-base
id=$(basename "$F" .c)
for mode in true lines; do
  for side in o n; do
    if [ $side = o ]; then R=$O; else R=$N; fi
    D=$B/${id}_${mode}_$side
    rm -rf "$D"; mkdir -p "$D"; cp "$F" "$D/p01.c"
    ( cd "$D" && timeout -k 5 120 $R/dccmake --no-config --dcc-input p01.c --dcc-output p01 \
      --dcc-debug $mode --dcc-tool $R/dcc --dccpeep-tool $R/dccpeep --dccrtlstrip-tool $R/dccrtlstrip \
      --m80c-tool $R/m80c --l80c-tool $R/l80c --dcc-runtime $R/DCCRTL.MAC --dcc-include-directory $R >build.log 2>&1; echo $? >rc.txt )
  done
  ro=$B/${id}_${mode}_o; rn=$B/${id}_${mode}_n
  if [ "$(cat $ro/rc.txt)" != "$(cat $rn/rc.txt)" ]; then echo "RCDIFF $F $mode"; fi
  for f in $(cd $ro; find . -type f \( -iname '*.dbg' -o -iname '*.mac' -o -iname '*.com' -o -iname '*.sym' -o -iname '*.map' \) | sort); do
    if [ ! -f "$rn/$f" ]; then echo "MISSING $F $mode $f"; continue; fi
    if ! cmp -s <(grep -a -v -E "v4\.0\.0-[0-9]+-g" "$ro/$f") <(grep -a -v -E "v4\.0\.0-[0-9]+-g" "$rn/$f"); then echo "DIFF $F $mode $f"; diff <(grep -a -v -E "v4\.0\.0-[0-9]+-g" "$ro/$f") <(grep -a -v -E "v4\.0\.0-[0-9]+-g" "$rn/$f") | head -4; fi
  done
  nf=$(cd $ro; find . -type f -iname '*.dbg' | wc -l)
  echo "info $F $mode rc=$(cat $ro/rc.txt) dbgfiles=$nf"
  rm -rf "$ro" "$rn"
done
