#include <stdio.h>
enum { n = 6 };
static unsigned e1(int n) { unsigned r = 0; { enum { n = 7 }; r = (unsigned)n; } return r * 10u + (unsigned)n; }
static unsigned e2(void) { unsigned r = 0; for (int n = 3; n < 5; n++) { enum { n = 8 }; r += (unsigned)n; } return r; }
static unsigned e3(void) { unsigned r = 0; static int n = 2; { enum { n = 5 }; r = (unsigned)n; } return r * 10u + (unsigned)n; }
static unsigned e4(int *n) { unsigned r = 0; { int n2 = 1; r = (unsigned)(*n + n2); } { char *n = "ab"; r += (unsigned)n[1]; } return r; }
static unsigned e5(void) { unsigned r = 0; { unsigned char n = 3; r = n < 4 ? 40u : 50u; r += (unsigned)(n == 3); r += n ? 100u : 0u; } return r; }
static unsigned e6(void) { unsigned r = 0; int q = 0; { int n = 1; q = n; q += n > 0 && n < 3; } r = (unsigned)q; { long n = 2L; r += (unsigned)(n << 3); } return r; }
int main(void){ int z = 4; printf("%u %u %u %u %u %u\n", e1(2), e2(), e3(), e4(&z), e5(), e6()); return 0; }
