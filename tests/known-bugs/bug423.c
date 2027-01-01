#include <stdio.h>
static int x[2] = {2, 2};
static inline int f(int n, int o[n++]) { return n; }
static inline int g(int n, int o[x[0]++]) { return n; }
static inline int h(int n, int o[++x[1]]) { return n; }
int main(void) { int r = f(4, x); printf("%d\n", r); r = g(4, x); printf("%d %d\n", r, x[0]); r = h(4, x); printf("%d %d\n", r, x[1]); return 0; }
