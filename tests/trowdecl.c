/* The row behind a pointer in every kind of declaration: a typedef of the
 * pointer (BUG-198, BUG-370), a static local or a member (BUG-277), and a
 * parameter declared as an array of an array typedef (BUG-382). */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef int16_t grid[2][3];
typedef row *Rp;
typedef int16_t (*Q)[3];
typedef row (*Rq)[2];
typedef row *Rt[2];

struct S { Rp r; grid *g; row (*q)[2]; int16_t (*f)(row *), *next; Rt t; };

int16_t buf[24];
Rp gr;
Q gq = (Q)buf;
Rq grq = (Rq)buf;
struct S s;

static int16_t p1(row z) { return z[1]; }
static int16_t p2(row z[2]) { return z[1][2]; }
static int16_t p3(grid z) { z++; return z[0][1]; }
static int16_t p4(grid z[2], int k) { return z[k][k][2]; }
static int16_t p5(row z[2][2]) { return z[1][1][0]; }
static int16_t p6(row (*z)[2]) { return z[1][1][1]; }
static int16_t p7(Rp z) { return z[1][2]; }
static int16_t (*pp)(row z[2]) = p2;

static int off(const void *p) { return (int)((const char *)p - (const char *)buf) / 2; }

int main(void)
{
    static Rp sr;
    static int16_t (*sq)[3];
    struct S *ps = &s;
    Rp r, *rr = &r, two[2];
    Q q;
    int k = 1;

    for (k = 0; k < 24; k++) buf[k] = k;
    k = 1;
    r = gr = sr = (row *)buf; q = sq = gq;
    gr++; r += k; q += 2; sr++; sq += k;
    printf("%d %d %d %d %d\n", off(gr), off(r), off(q), off(sr), off(sq));
    printf("%d %d %d %d\n", gr[1][2], r[k][0], sq[1][1], (*grq)[1][1]);
    printf("%d %d %d\n", (int)(sizeof gr == sizeof(char *)), (int)(sizeof *gr / 2), (int)(sizeof *grq / 2));
    s.r = (row *)buf; s.g = (grid *)buf; s.q = grq; s.next = buf; s.t[1] = r;
    s.r++; ps->g += k; s.next += k;
    printf("%d %d %d %d %d\n", off(s.r), off(s.g), off(s.next), off(s.r[k] + 1), off(&s.g[1]));
    printf("%d %d %d %d\n", s.r[1][2], (*ps->r)[1], ps->g[1][1][2], (*s.q)[1][2]);
    two[1] = r;
    printf("%d %d %d\n", *rr == r, two[1] == r, s.t[1] == r);
    printf("%d %d %d %d\n", p1(buf), p2((row *)buf), p3((row *)buf), p4((grid *)buf, k));
    printf("%d %d %d %d\n", p5((grid *)buf), p6((grid *)buf), p7((row *)buf), pp((row *)buf));
    return 0;
}
