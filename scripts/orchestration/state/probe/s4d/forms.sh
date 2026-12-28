#!/bin/sh
# forms.sh PARENT CUR < expressions: each in a nested block and at function scope; clang vs parent vs cur
export P=$1 C=$2 S=$(mktemp -d); trap "rm -rf $S" EXIT
awk '{print NR"\t"$0}' | tr '\n' '\0' | xargs -0 -P 12 -I{} sh -c '
n=$(printf "%s" "$1" | cut -f1); e=$(printf "%s" "$1" | cut -f2-)
for b in B F; do d=$S/$n$b; mkdir -p $d; [ $b = B ] && o="if (k < 9) {" c="}" || o= c=
{ printf "%s\n" "#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; }; struct B { int i; struct A arr[2]; int32_t v[4]; };
long f(int k, int j) { $o int32_t lm[4][3]; int32_t (*rp)[3]; struct B b; struct B *pb = &b; int32_t la[6]; int32_t *q = la + 1; int x, y; for (x = 0; x < 4; x++) for (y = 0; y < 3; y++) lm[x][y] = 1000L * x + y; for (x = 0; x < 6; x++) la[x] = x + 70000L; rp = lm + 2; b.i = 0; b.v[1] = 9; b.v[0] = 8; b.v[2] = 7; (void)pb; (void)rp; (void)q;"; printf "%s\n" "return $e; $c"; [ $b = B ] && echo "return 0;"; printf "%s\n" "}
int main(void) { printf(\"%ld %ld\\n\", f(0, 2), f(1, 1)); return 0; }"; } > $d/k.c
clang -w -std=gnu99 $d/k.c -o $d/h 2>/dev/null && $d/h > $d/x || { echo "$b $e: CLANG"; continue; }
r=; for w in $P $C; do (cd $w; ./dccmake dcc-input=$d/k.c dcc-output=T dcc-build-dir=$d/t dcc-peep=false dcc-stack-check=false dcc-stack-bytes=2048 dcc-flongio=true ntvcm-tool=ntvcm >/dev/null 2>&1) && (cd $d/t; ntvcm -s:0 T.COM | tr -d "\r" > ../y; cmp -s ../x ../y && echo ok || echo WRONG) || echo rejected; rm -rf $d/t; done > $d/r
echo "$b $(paste -sd" " $d/r) : $e"; done' _ {} | sort -k2,3
