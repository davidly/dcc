#!/bin/bash
# gen.sh <shape> <count>: prints a program with <count> repeated blocks of one shape
shape=$1; n=$2
echo '#include <stdio.h>'
echo 'int main(void) { int s = 0; int n = 2;'
for ((i = 0; i < n; i++)); do
  case $shape in
    blk) echo '{ int v = s; s = v + 1; }';;
    for) echo 'for (volatile int i = 0; i < n; ++i) s += i + 1;';;
    szf) echo '{ char t[7]; short u[3]; s += (int)(sizeof t + sizeof u); }';;
  esac
done
echo 'printf("%d\n", s); return 0; }'
