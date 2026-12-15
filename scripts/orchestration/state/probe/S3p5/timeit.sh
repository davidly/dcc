#!/bin/bash
# timeit.sh: best-of-5 user+sys compile time per file and configuration (base, shadow=1, flip=3, flip+once=4, -fno-narrow)
W=/home/dave/dcc-wt/s3p5
B=/home/dave/dcc-wt/s3p5-base
P=/home/dave/dcc-plan/probe/S3p5
for f in tests/a1.c tests/attnc11.c tests/cint.c tests/tcapblk.c tests/tbigfunc.c; do
  [ -f "$W/$f" ] || { echo "missing $f"; continue; }
  line="$f"
  for cfg in base nonarrow m1 m3 m4; do
    best=999999
    for i in 1 2 3 4 5; do
      case $cfg in
        base) /usr/bin/time -o $P/o/t.txt -f "%U %S" $B/dcc -I$B $B/$f -o $P/o/t.mac >/dev/null 2>&1 ;;
        nonarrow) /usr/bin/time -o $P/o/t.txt -f "%U %S" $B/dcc -I$B -fno-narrow $B/$f -o $P/o/t.mac >/dev/null 2>&1 ;;
        m1) DCC_S3P5=1 /usr/bin/time -o $P/o/t.txt -f "%U %S" $W/dcc -I$W $W/$f -o $P/o/t.mac >/dev/null 2>&1 ;;
        m3) DCC_S3P5=3 /usr/bin/time -o $P/o/t.txt -f "%U %S" $W/dcc -I$W $W/$f -o $P/o/t.mac >/dev/null 2>&1 ;;
        m4) DCC_S3P5=4 /usr/bin/time -o $P/o/t.txt -f "%U %S" $W/dcc -I$W $W/$f -o $P/o/t.mac >/dev/null 2>&1 ;;
      esac
      t=$(awk '{printf "%d", ($1+$2)*1000}' $P/o/t.txt)
      [ "$t" -lt "$best" ] && best=$t
    done
    line="$line $cfg=${best}ms"
  done
  echo "$line"
done
