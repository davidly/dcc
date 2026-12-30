/* The rows behind pointer members: `->` and `[]` through them, stores, and
 * rows whose elements are pointers. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { int16_t x, y; } St;
typedef St sar[2];
typedef sar *Sar;
typedef char *crow[2];
typedef crow *Cp;

St b[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
char *cc[2][2] = { { "ab", "cd" }, { "ef", "gh" } };
int16_t i1 = 11, i2 = 22;
int16_t *pp[2][2] = { { &i1, &i2 }, { &i2, &i1 } };

struct S { char pad; St (*v)[2]; Sar w; Cp r; char *(*t)[2]; int16_t *(*u)[2]; } s, *ps = &s;
St (*gv)[2];
Sar gw;
int k = 1;

int main(void)
{
    static St (*sv)[2];
    St *p;
    char *n;
    int16_t *z;

    s.v = s.w = gv = gw = sv = b;
    printf("%d %d %d\n", (*s.v)->y, (*ps->w)->x, (*gw)->y);
    (*s.v)->y = 9;
    (*gv)->x += 20;
    printf("%d %d\n", b[0][0].x, b[0][0].y);
    printf("%d ", (*sv++)->x);
    printf("%d\n", (*sv)->y);
    printf("%d ", (*s.v++)->x);
    printf("%d\n", (*ps->v)->x);
    printf("%d %d\n", (*s.w + 1)->y, (*++gv)->y);
    p = *s.v;
    printf("%d %d\n", p[1].x, s.w[k][1].y);

    s.r = s.t = cc;
    printf("%s %s %s\n", s.r[1][1], ps->t[k][0], *(*(s.t + 1) + 1));
    n = s.r[k][k];
    printf("%s %d %c\n", n, (int)strlen(s.t[0][1]), *s.r[1][0]);
    s.r[1][0] = "zz";
    s.t[1][1]++;
    s.r++;
    printf("%s %s\n", (*s.r)[0], s.r[0][1]);
    s.u = pp;
    z = s.u[1][1];
    *s.u[1][0] = 5;
    printf("%d %d\n", *z, i2);
    return 0;
}
