#include <stdio.h>
/* void inline bodies with statements; callee global stored through, caller local of the same name */
int gv;
int hits;
static inline void put(int v)
{
    if (v)
        gv = v;
    hits++;
}
static inline void clr(void)
{
    gv = 0;
}
int run(int n)
{
    int gv = 99;
    int hits = 55;
    put(n);
    clr();
    put(n + 1);
    return gv + hits + n;
}
int main(void)
{
    int r = run(2);
    printf("%d %d %d\n", r, gv, hits);
    return 0;
}
