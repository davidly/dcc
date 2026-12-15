#include <stdio.h>
/* ineligible callees (block local, static local, for-init) as controls, plus struct pointer */
struct S {
    int x;
    int y;
};
int total = 3;
static inline int blk(int n)
{
    int t = n * 2;
    return t + total;
}
static inline int stat(int n)
{
    static int calls;
    calls++;
    return n + calls + total;
}
static inline int loop(int n)
{
    int s = 0;
    int i;
    for (i = 0; i < n; i++)
        s += total;
    return s;
}
static inline int fld(struct S *s)
{
    return s->x + s->y + total;
}
int run(int n)
{
    struct S s;
    int total = 100;
    s.x = n;
    s.y = 2;
    return blk(n) + stat(n) + loop(n) + fld(&s) + total;
}
int main(void)
{
    printf("%d\n", run(4));
    return 0;
}
