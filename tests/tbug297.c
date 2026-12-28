/* BUG-297, BUG-300: sizeof in a constant expression takes every operand that
 * sizeof takes elsewhere: rows, parentheses, casts and unary operators. */
#include <stdint.h>
#include <stdio.h>

struct S { int16_t m[4][5]; int32_t l; };
typedef int8_t STR[4];
#define FIELD(t, f) sizeof(((t *)0)->f)
#define SHOW(e) { int8_t k[sizeof e]; k[0] = 0; printf(" %d", (int)sizeof k + k[0]); }

int16_t b[2][3];
struct S s, *p = &s;
int32_t field[FIELD(struct S, l)];
static int32_t call(void) { return 1; }

int main(void)
{
    int8_t x[3][5], (*c)[5] = x, g[2][3][4], *q = x[0];
    STR t[5];
    int16_t i = 1;

    x[0][0] = 1;
    g[0][0][0] = 1;
    t[0][0] = 1;
    SHOW(*b) SHOW(b[0]) SHOW(b[1][2]) SHOW(**b) SHOW(*(b + 1)) SHOW(*&b)
    printf("\n");
    SHOW(*c) SHOW(c[0]) SHOW((*c)[1]) SHOW(*(c + 1)) SHOW(*g) SHOW(g[0][1]) SHOW(**g) SHOW(*t)
    printf("\n");
    SHOW(p->m[0]) SHOW(*s.m) SHOW((*p).m) SHOW((&s)->m[1]) SHOW((s).l)
    printf("\n");
    SHOW((b)[0]) SHOW((b[0])[1]) SHOW((q)[0]) SHOW(*(q + 1)) SHOW((q + 1)[0]) SHOW("abc"[0])
    printf("\n");
    SHOW(((int8_t)i)) SHOW(((int32_t)q[0])) SHOW((call)()) SHOW(-s.l) SHOW((i + s.l)) SHOW(~s.l)
    printf("\n");
    printf("%d %d\n", (int)(sizeof field / sizeof(field)[0]), (int)(x[0][0] + g[0][0][0] + t[0][0] + call() + i));
    return 0;
}
