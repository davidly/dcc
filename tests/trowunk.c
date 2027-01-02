/* Pointers to an array of unknown length (BUG-431) and the address of an array
 * parameter (BUG-432). */
#include <stdint.h>
#include <stdio.h>

extern int16_t late[];
extern int16_t later[][3];

int16_t a[4] = { 11, 12, 13, 14 };
int16_t g[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
int32_t w[3] = { 100001, 100002, 100003 };
int8_t c[2][2][3] = { { { 1, 2, 3 }, { 4, 5, 6 } }, { { 7, 8, 9 }, { 10, 11, 12 } } };
int16_t *t[2][2] = { { a, a + 1 }, { a + 2, a + 3 } };
int16_t (*pa)[] = &a;
int32_t (*pw)[] = &w;

static int16_t unknown(int16_t (*p)[], int16_t i) { return **p * 100 + (*p)[i]; }
static inline int16_t inlined(int16_t (*p)[], int16_t i) { return *(*p + i) + i[*p]; }
static int16_t address(int16_t p[][3], int16_t i) { return (*&p)[1][2] * 10 + (&p)[0][i][0]; }
static int16_t deep(int8_t p[][2][3], int16_t i) { return (*(&p + 0))[i][1][2] + **(*&p)[1]; }
static inline int16_t pointers(int16_t *p[][2], int16_t i) { return *(*&p)[i][1] + **(&p)[0][i]; }

static int16_t moved(int16_t p[][3])
{
    ++*&p;
    return p[0][1] + (int16_t)sizeof **&p;
}

int main(void)
{
    int16_t l[3] = { 21, 22, 23 };
    int16_t (*pl)[] = &l;

    printf("%d %d %ld\n", **pa, *(*pa + 2), (long)**pw);
    printf("%d %d\n", **pl, *(*pl + 1));
    (*pa)[1] = 42;
    **pl = 20;
    printf("%d %d\n", a[1], l[0]);
    printf("%d %d\n", unknown(&a, 3), unknown(&l, 2));
    printf("%d %d\n", inlined(&a, 1), inlined(pl, 2));
    printf("%d %d\n", **&late, (*&late)[1]);
    printf("%d %d\n", (*&later)[1][2], *(*&later)[0]);
    printf("%d %d\n", address(g, 1), address(later, 0));
    printf("%d %d\n", deep(c, 1), pointers(t, 1));
    printf("%d\n", moved(g));
    return 0;
}

int16_t late[2] = { 31, 32 };
int16_t later[2][3] = { { 51, 52, 53 }, { 54, 55, 56 } };
