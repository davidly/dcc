/* BUG-291: dccpeep turned a 16-bit compare with a constant into a byte test and
 * dropped the load of DE, which a later statement read as the local. */
#include <stdio.h>
int A = 48, C = 13;
static inline int inl1(int B) { int t = B + C; return t; }
static void P(int v) { printf("%d ", v & 0xfff); }
static int f2(int C) { int r=0; int B[3]={C-A,C}; if (C+A) { int B = A, A = (C|(C&inl1(B))); struct { int A, B; } t19 = { ((B+C)+(1^C)), C }; int t21 = ((4==A)+(A?A:A)); P(A); } return r; }
int main(void) { printf("%d\n", f2(3)); return 0; }
