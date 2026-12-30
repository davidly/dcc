/* BUG-368: a declarator after a function pointer with array type parameters
 * keeps the type of the declaration. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef int16_t grid[2][3];

static int16_t a[24];
static int16_t (*f)(row *), *p, v[4];
int16_t (*g)(grid *, int), *q, **pp;
static row *(*h)(grid *), x;
struct S { int16_t (*m)(row *), *next; } s;

static int16_t first(row *r) { return (*r)[1]; }

static int off(const void *r) { return (int)((const char *)r - (const char *)a); }

int main(void)
{
    int16_t (*l)(row *), *lp, lv[4];
    static int16_t (*sl)(row *), *sp;
    int k = 2;

    a[1] = 7;
    f = first; l = first; sl = first; s.m = first;
    p = q = lp = sp = s.next = a;
    pp = &q;
    p += k; q += k; lp += k; sp += k; s.next += k;
    printf("%d %d %d %d %d %d\n", off(p), off(q), off(lp), off(sp), off(s.next), off(*pp));
    printf("%d %d %d\n", (int)(sizeof v / 2), (int)(sizeof lv / 2), (int)(sizeof x / 2));
    v[3] = 5; lv[3] = 6; x[2] = 8;
    printf("%d %d %d\n", v[3], lv[3], x[2]);
    printf("%d %d %d %d\n", f((row *)a), l((row *)a), sl((row *)a), s.m((row *)a));
    return g == 0 && h == 0 ? 0 : 1;
}
