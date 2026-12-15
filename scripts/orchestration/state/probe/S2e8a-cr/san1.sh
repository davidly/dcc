#!/bin/sh
# san1.sh FILE : compile FILE with the sanitizer build (audit unset and =1, default and -g); print FILE if a sanitizer report shows
R=/home/dave/dcc-wt/cr-s2e8a-asan
F="$1"
W=/home/dave/dcc-plan/probe/S2e8a-cr/work/san_$$
mkdir -p "$W"
export ASAN_OPTIONS=detect_leaks=0:abort_on_error=0
export UBSAN_OPTIONS=print_stacktrace=1
for aud in 0 1; do
  for fl in "" "-fno-narrow"; do
    if [ "$aud" = 1 ]; then export DCC_BIND_AUDIT=1; else unset DCC_BIND_AUDIT; fi
    timeout -k 5 120 $R/dcc -I$R "$F" -o "$W/o.mac" $fl >"$W/out.txt" 2>"$W/err.txt"
    if grep -q "runtime error\|AddressSanitizer\|LeakSanitizer" "$W/err.txt"; then
      echo "SAN $F aud=$aud fl=$fl"
      grep -m2 "runtime error\|AddressSanitizer" "$W/err.txt"
    fi
  done
done
rm -rf "$W"
