/* `f(*p++)` of a global pointer reads through the pointer it had before the
 * step (BUG-383). */
#include <stdint.h>
#include <stdio.h>

struct N { int16_t x; int16_t *q; };
int16_t a[4] = { 10, 20, 30, 40 };
int16_t *tab[3] = { a, a + 1, a + 2 };
struct N n[3] = { { 1, a }, { 2, a + 1 }, { 3, a + 2 } };
int16_t **v;
struct N *g;

static int16_t get(int16_t *q) { return *q; }

static int16_t both(int16_t k)
{
    int16_t sum = get(*v++) + k;

    return sum + get(*v++) * 10;
}

static int16_t members(int16_t k)
{
    int16_t sum = get(g++->q) + k;

    return sum * 10 + get(g--->q);
}

int main(void)
{
    v = tab;
    g = n;
    printf("%d\n", both(1));
    printf("%d ", (int)(v - tab));
    printf("%d\n", get(*v--));
    printf("%d\n", get(*v));
    printf("%d ", members(2));
    printf("%d\n", (int)(g - n));
    return 0;
}
