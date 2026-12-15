#!/bin/bash
# timeit2.sh: best-of-7 user+sys compile time, base vs fix, for the 5 biggest files; then
# corpus total (tests/*.c, one process, best of 3 alternating rounds) of user+sys.
W=/home/dave/dcc-wt/s3p5
B=/home/dave/dcc-wt/s3p5-base
P=/home/dave/dcc-plan/probe/S3p5
for f in tests/a1.c tests/attnc11.c tests/cint.c tests/tcapblk.c tests/tbigfunc.c; do
  line="$f"
  for cfg in base fix base fix; do
    best=999999
    for i in 1 2 3 4 5 6 7; do
      if [ $cfg = base ]; then R=$B; else R=$W; fi
      /usr/bin/time -o $P/o/t.txt -f "%U %S" $R/dcc -I$R $R/$f -o $P/o/t.mac >/dev/null 2>&1
      t=$(awk '{printf "%d", ($1+$2)*1000}' $P/o/t.txt)
      [ "$t" -lt "$best" ] && best=$t
    done
    line="$line $cfg=${best}ms"
  done
  echo "$line"
done
for round in 1 2 3; do
  for cfg in base fix; do
    if [ $cfg = base ]; then R=$B; else R=$W; fi
    /usr/bin/time -o $P/o/tc.txt -f "%U %S" bash -c "for f in $W/tests/*.c; do $R/dcc -I$R \$f -o $P/o/tc.mac >/dev/null 2>&1; done"
    echo "corpus round $round $cfg $(awk '{printf "%.2f", $1+$2}' $P/o/tc.txt)s"
  done
done
