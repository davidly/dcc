/* Address constants that step over rows (BUG-280). */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef row *Rp;
typedef int16_t (*R)[3];

int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
struct M { int16_t pad; int16_t m[3][2]; } m = { 9, { { 1, 2 }, { 3, 4 }, { 5, 6 } } };
int16_t (*p1)[3] = { a + 1 };
int16_t (*p2)[3] = (int16_t (*)[3])(a + 2);
int16_t (*p3)[2] = &m.m[1];
Rp p4 = (Rp)a + 1;
R p5 = 1 + (row *)a;
row *p6 = (void *)(a + 3);
row *p7 = &((row *)a)[2];
row *p8 = (row *)((char *)a + 6) + 1;
int16_t *p9 = a[1] + 2;
int16_t *p10 = &a[3][1];
row *list[3] = { a, (Rp)a + 2, &a[3] };
struct S { char c; Rp r; int16_t n; } s = { 1, a + 1, 3 }, t[2] = { { 1, a, 2 }, [1].r = (row *)a + 3 };

static int off(const void *p) { return (int)((const char *)p - (const char *)a); }

int main(void)
{
    static Rp q = (Rp)a + 1;
    static struct S u = { 1, (row *)a + 2, 4 };

    printf("%d %d %d\n", off(p1), off(p2), p3[0][1]);
    printf("%d %d %d %d %d\n", off(p4), off(p5), off(p6), off(p7), off(p8));
    printf("%d %d\n", *p9, *p10);
    printf("%d %d %d\n", off(list[0]), off(list[1]), off(list[2]));
    printf("%d %d %d %d\n", off(s.r), s.n, off(t[0].r), off(t[1].r));
    printf("%d %d %d\n", off(q), off(u.r), u.n);
    return 0;
}
