/* BUG-369: a declarator after a pointer at file scope starts again from the
 * type of the declaration, whatever the parameters or the initializer of the
 * last one named. */
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
static int16_t buf[24];
row *p1, x1;
row x2, *p2, x3;
row *p4, *p5, x4;
char *a, b;
long *la, lb, *lc;
const char *s1 = "x", c1 = 'c';
volatile char *va, vb;
extern char *ea, eb;
char eb = 3, *ea = &eb;
struct P { int x, y; } *pp, pv = { 4, 5 }, *pq = &pv;

typedef int Fn(int);
static int inc(int x) { return x + 1; }
static int twice(int x) { return x * 2; }
typedef Fn *Fp;
Fp one = inc, two = twice;
int16_t *f(row *r), n = 7;
int16_t *a1 = (int16_t *)(row *)buf, n1 = 8, z1;
typedef struct S { int16_t x, y; } St;
St *fs(row *r), *as, vs;
typedef row *Rp;
static Rp rows(void) { return (row *)buf; }
Rp (*fr)(void) = rows, *gap;
int16_t *f(row *r) { return *r; }
St *fs(row *r) { return (St *)*r; }

int main(void)
{
    p1 = p2 = p4 = p5 = (row *)buf;
    printf("%d %d %d %d\n", (int)sizeof x1, (int)sizeof x2, (int)sizeof x3, (int)sizeof x4);
    printf("%d %d %d\n", (int)sizeof b, (int)(sizeof lb == sizeof *la), (int)(sizeof *lc == sizeof *la));
    printf("%d %d\n", (int)((char *)(p1 + 1) - (char *)p1), (int)((char *)(p2 + 1) - (char *)p2));
    printf("%d %d\n", (int)((char *)(p4 + 1) - (char *)p4), (int)((char *)(p5 + 1) - (char *)p5));
    printf("%s %c %d\n", s1, c1, (int)sizeof vb);
    pp = pq;
    printf("%d %d %d %d\n", *ea, (int)sizeof eb, pp->y, pv.x);
    printf("%d %d %d %d\n", one(5), (*two)(3), n, n1);
    buf[3] = 9; buf[5] = 4;
    gap = 0; p1 = fr(); p2 = p1; as = fs(p1 + 1);
    printf("%d %d %d %d %d\n", as[1].x, f(p1 + 1)[2], z1 ? 1 : 0, (int)(sizeof fr == sizeof a1), p2[1][0]);
    return 0;
}
