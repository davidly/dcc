/* static inline callees recorded and cloned at call sites, with local temp and loops */
#include <stdio.h>

static inline int sq(int x) { return x * x; }
static inline int twice(int x) { int t = x + 1; return t * 2; }
static inline void bump(int *p) { *p += 2; }
static inline int pick(int a, int b) { return a > b ? a : b; }

static int use(int n)
{
    int i, s = 0;

    for (i = 0; i < n; i++) {
        s += sq(i) + twice(i);
        bump(&s);
        s = pick(s, i * 3);
    }
lbl:
    if (s > 1000)
        goto lbl2;
    return s;
lbl2:
    return sq(sq(s));
}

int main(void)
{
    printf("%d\n", use(4));
    return 0;
}
