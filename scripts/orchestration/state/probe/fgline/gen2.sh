#!/bin/bash
shape=$1; n=$2
echo '#include <stdio.h>'
case $shape in
 fn) for ((i=0;i<n;i++)); do echo "static int f$i(int x) { int v = x + $i; return v * 2; }"; done
     echo 'int main(void) { int s = 0;'; for ((i=0;i<n;i++)); do echo "s += f$i(s);"; done; echo 'printf("%d\n", s); return 0; }';;
 loc) echo 'int main(void) { int s = 0;'; for ((i=0;i<n;i++)); do echo "int a$i = s + $i; s += a$i;"; done; echo 'printf("%d\n", s); return 0; }';;
 lab) echo 'int main(void) { int s = 0;'; for ((i=0;i<n;i++)); do echo "L$i: s += $i; if (s < 0) goto L$i;"; done; echo 'printf("%d\n", s); return 0; }';;
 sta) echo 'int main(void) { int s = 0;'; for ((i=0;i<n;i++)); do echo "{ static int k$i = $i; s += k$i++; }"; done; echo 'printf("%d\n", s); return 0; }';;
 gl) for ((i=0;i<n;i++)); do echo "static int g$i = $i;"; done; echo 'int main(void) { int s = 0;'; for ((i=0;i<n;i++)); do echo "s += g$i;"; done; echo 'printf("%d\n", s); return 0; }';;
esac
