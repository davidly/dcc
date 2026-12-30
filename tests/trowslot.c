/* Inlined calls that share an argument slot, one with rows and one without;
 * a `void *` argument of an inlined pointer parameter; a second step from a
 * row of pointers; a cast to `T (**)[N]`. */
#include <stdint.h>
#include <stdio.h>

typedef struct { int16_t x, y; } St;
typedef int32_t lrow[3];
typedef int8_t brow[2];

St s[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
int16_t v[2] = { 7, 9 };
int32_t lv[2] = { 70000, 5 };
char text[] = "ab";
lrow la[4] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
brow ba[4] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
lrow *tt[2][3];
lrow *t[4];
int32_t *u[2][3];
brow *bt[2];
int16_t n = 3, k = 1;

static inline int16_t rows(St (*p)[2]) { return (*p)[1].y; }
static inline int16_t first(int16_t *p) { return *p; }
static inline int16_t second(int16_t *p) { return p[1]; }
static inline int32_t wide(int32_t *p) { return *(p + 1); }
static inline char letter(char *p) { return p[1]; }
static inline int32_t row(lrow *p) { return (*p)[1]; }
static inline int32_t sum(lrow *p, int16_t i) { return row(p + i) + row(p); }
static inline int32_t deep(lrow **p) { return p[1][1][2]; }
static int16_t where(brow *p) { return (int16_t)(p - ba); }

int main(void)
{
    void *any;
    int16_t i;

    printf("%d %d %d\n", first(v), rows(s), second(v));
    printf("%d %c %ld\n", rows(s + 1), letter(text), (long)wide(lv));
    printf("%ld %d %ld\n", (long)sum(la, 2), first(v + 1), (long)row(la + 3));

    for (i = 0; i < 6; ++i) {
        tt[i / 3][i % 3] = la + i % 4;
        u[i / 3][i % 3] = la[i % 4];
    }
    for (i = 0; i < 4; ++i)
        t[i] = la + i;
    any = t;
    printf("%ld ", (long)deep(any));
    any = la;
    printf("%ld ", (long)row(any));
    any = lv;
    printf("%ld %ld\n", (long)wide(any), (long)deep((void *)(t + 1)));

    printf("%d %d %d\n", (int)(tt[0] + n - 1 - &tt[0][0]), (int)(*tt + k + k - *tt),
           (int)((&t)[0] + 2 - 1 - t));
    printf("%d %d %d\n", (int)((*&t + 1) - t), (int)(u[0] + n - 1 - &u[0][0]), (int)(*(tt + 1) + k + k - &tt[0][0]));

    bt[1] = ba + 3;
    any = bt;
    printf("%d %d %d\n", where(((int8_t (**)[2])any)[1]), (*((int8_t (**)[2])any)[1])[1],
           (int)sizeof **(int8_t (**)[2])any);
    return 0;
}
