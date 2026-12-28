/* An int object that would fit in bytes keeps its declared width when a sizeof
 * operand names it, also in a declaration, a type name or a case label. */
#include <stdio.h>
#include <stdint.h>
static int f1(void) { int16_t a[3], b[sizeof a]; b[0] = 1; return (int)sizeof b + b[0]; }
static int f2(void) { int16_t a[3]; int8_t b[sizeof a]; b[0] = a[0] = 1; return (int)sizeof b + b[0] + a[0]; }
static int f3(void) { int16_t a[3]; int n = sizeof a; a[0] = 1; return n + a[0]; }
static int f4(void) { int16_t a[3]; a[0] = 1; { int n = sizeof(a), m = a[0]; return n + m; } }
static int f5(void) { int16_t a[3]; a[0] = 1; for (int i = 0; i < 1; i++) { int8_t c[sizeof(a)]; c[0] = 1; a[1] = sizeof c; } return a[0] + a[1]; }
static int f6(void) { int16_t a[3]; a[0] = 1; { typedef int8_t T[sizeof a]; T t; t[0] = 2; return (int)sizeof t + t[0] + a[0]; } }
static int f7(void) { register int16_t i; int8_t b[sizeof i]; i = 1; b[0] = 2; return (int)sizeof b + b[0] + i; }
static int f8(void) { int16_t a[3]; a[0] = 1; { static int8_t c[sizeof a]; c[0] = 1; return (int)sizeof c + c[0] + a[0]; } }
static int f9(void) { int16_t a[3]; a[0] = 1; return (int)sizeof(int8_t[sizeof a]) + a[0]; }
static int f10(void) { int16_t a[3]; a[0] = 1; return (int)sizeof((a)) + a[0]; }
static int f11(void) { int16_t a[3]; a[0] = 1; return (int)sizeof(a[0]) + (int)sizeof *a + a[0]; }
static int f12(void) { int s = 0; for (int16_t i = 0; i < 3; i++) { int8_t b[sizeof i]; b[0] = 1; s += (int)sizeof b + b[0]; } return s; }
static int f13(void) { int16_t a[3]; a[0] = 1; { enum { N = sizeof a }; return N + a[0]; } }
static int f14(void) { int16_t a[3]; a[0] = 1; switch (a[0]) { case sizeof a: return 9; case 4: return 8; } return a[0]; }
int main(void) { printf("%d %d %d %d %d %d %d\n", f1(), f2(), f3(), f4(), f5(), f6(), f7()); printf("%d %d %d %d %d %d %d\n", f8(), f9(), f10(), f11(), f12(), f13(), f14()); return 0; }
