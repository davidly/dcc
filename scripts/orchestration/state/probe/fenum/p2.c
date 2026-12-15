#include <stdio.h>
enum { n = 6 };
static unsigned id_of(unsigned v) { return v; }
static unsigned a1(void) { int v[4]; unsigned r = 0; v[0]=1; v[1]=20; v[2]=30; v[3]=40; { int n = 2; r = (unsigned)v[n] + (unsigned)v[n - 1]; } return r; }
static unsigned a2(void) { int v[4]; unsigned r = 0; v[0]=1; v[1]=20; v[2]=30; v[3]=40; { int n = 2; r += (unsigned)*(v + n + 1); } return r; }
static unsigned a3(void) { unsigned r = 0; { int n = 2; r += id_of((unsigned)n) + (unsigned)-(-n); } return r; }
int main(void){ printf("%u %u %u\n", a1(), a2(), a3()); return 0; }
