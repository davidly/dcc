#include <stdio.h>

int gd = 7;
char ga[3];
enum { K = 10 };
struct d { int a; };
typedef int T;

/* r01: own-initialiser visibility: inner d visible in its initialiser */
int r01(void) { char d = 1; { int d = sizeof(d); return d == (int)sizeof(int); } }
/* r02: array bound names the OUTER same-spelling array */
int r02(void) { char a[3]; { char a[sizeof(a)]; return (int)sizeof(a) == 3; } }
/* r03: x visible after its declarator inside its own initialiser */
int r03(void) { int x = (x = 5, x + 1); return x; }
/* r04: for-init declaration ends with the loop */
int r04(void) { int i = 100, s = 0; for (int i = 0; i < 3; i++) s += i; return i + s; }
/* r05: for-init declarator visible in own init expr (sizeof) */
int r05(void) { char i = 1; int s = 0; for (int i = sizeof(i); i < 5; i++) s++; return s; }
/* r06: switch body declaration scope + case labels */
int r06(int v) { switch (v) { int q; case 1: q = 11; return q; default: q = 22; return q; } }
/* r07: label namespace is separate from ordinary identifiers */
int r07(void) { int L = 1; goto L; L = 5; L: return L; }
/* r08: enumerator visible in later enumerator's init */
int r08(void) { enum { A = 1, B = A + 1, C = B * 3 }; return C; }
/* r09: enumerator shadows file-scope enumerator AFTER its own init: K's init sees outer K */
int r09(void) { { enum { K = K + 1 }; return K; } }
/* r10: block-local enumerator shadows file-scope enumerator */
int r10(void) { { enum { K = 7 }; return K; } }
/* r11: inner block ends, outer visible again */
int r11(void) { int s = 1; { int s = 2; s++; } return s; }
/* r12: use before a later same-block declaration sees the outer name */
int r12(void) { int v = 1; { int r = v; int v = 2; return r * 10 + v; } }
/* r13: member names are not ordinary identifiers */
int r13(void) { int n = 4; struct S { int n; } s; s.n = 5; return n * 10 + s.n; }
/* r14: tag namespace separate from ordinary */
int r14(void) { struct d v; int d = 3; v.a = 4; return d * 10 + v.a; }
/* r15: static local, same-named nested shadow */
int r15(void) { static int sv = 5; { int sv = 6; sv++; } return sv; }
/* r16: static local sees itself in sizeof of own init */
int r16(void) { static int sv = sizeof(sv); return sv == (int)sizeof(int); }
/* r17: variable shadows a typedef name */
int r17(void) { { int T = 3; return T; } }
/* r18: nested compound; inner declaration of name used in the outer after */
int r18(void) { int t = 1; if (t) { int t2 = t + 1; t = t2; } return t; }
/* r19: parameter shadowed by body-top declaration is ILLEGAL; use nested block */
int r19(int p) { { int p = 9; p++; } return p; }
/* r20: global shadowed by local, then block restores global */
int r20(void) { int gd = 1; { extern int gd; return gd; } }
/* r21: a local declared after use in same block: outer global during the use */
int r21(void) { int r = gd; int gd = 100; return r + gd; }
/* r22: for-init declares two variables, second sees first */
int r22(void) { int s = 0; for (int i = 1, j = i + 1; i < 3; i++) s += j; return s; }
/* r23: while-body declaration repeated each iteration */
int r23(void) { int n = 0, s = 0; while (n < 3) { int t = n; s += t; n++; } return s; }
/* r24: do-body name used in condition refers to OUTER (body scope ended) */
int r24(void) { int c = 0, t = 2; do { int t = 0; c++; } while (c < t); return c; }

int main(void)
{
    printf("%d %d %d %d %d\n", r01(), r02(), r03(), r04(), r05());
    printf("%d %d %d %d %d\n", r06(1), r06(2), r07(), r08(), r09());
    printf("%d %d %d %d %d\n", r10(), r11(), r12(), r13(), r14());
    printf("%d %d %d %d %d\n", r15(), r16(), r17(), r18(), r19(1));
    printf("%d %d %d %d %d\n", r20(), r21(), r22(), r23(), r24());
    return 0;
}
