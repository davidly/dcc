#include <stdio.h>
static int c; static int t(int a) { c++; return a; }
static int (*tab[2])(int) = { t, t }; static int (*fp)(int) = t;
static int f(int n, int o[tab[1](3)], int q[(*fp)(2)]) { return n; }
static int g(int n, int o[fp(3)]) { return n; }
static int a[4];
int main(void) { int r = f(4, a, a); printf("%d %d\n", r, c); r = g(4, a); printf("%d %d\n", r, c); return 0; }
