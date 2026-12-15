#include <stdio.h>
/* macro-expanded names in the callee body */
#define LIM limit
#define GET(x) ((x) + LIM)
int limit = 9;
static inline int clamp(int v)
{
    return GET(v);
}
static inline int cl2(int LIM2)
{
    return LIM2 + LIM;
}
int run(int n)
{
    int limit = 1000;
    return clamp(n) + cl2(limit) + limit;
}
int main(void)
{
    printf("%d\n", run(5));
    return 0;
}
