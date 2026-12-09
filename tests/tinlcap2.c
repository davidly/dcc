/*
 * tinlcap2.c - regression test: names an inlined callee body takes from
 * macro expansion, a callee's call target, and the operand of its sizeof bind
 * to the callee's file-scope declaration, not to a caller local of the same
 * name (see tinlcap1.c). A caller local function pointer named like the called
 * function must not capture the call; a caller int named like a global char
 * array must not change sizeof(array). Expected output comes from the host
 * compiler. The enumerator and the parameter named like a caller variable are
 * controls that were already right.
 */
#include <stdio.h>

#define LIM limit
#define GET(x) ((x) + LIM)

enum { K = 5 };

int limit = 9;
char garr[10];

int helper(int x)
{
    return x * 3;
}

static int other(int x)
{
    return x + 1000;
}

static inline int clamp(int v)
{
    return GET(v);
}

static inline int cl2(int LIM2)
{
    return LIM2 + LIM;
}

static inline int viah(int x)
{
    return helper(x) + 1;
}

static inline int szg(int d)
{
    return (int)sizeof(garr) + d;
}

static inline int addk(int x)
{
    return x + K;
}

int macro(int n)
{
    int limit = 1000;
    return clamp(n) + cl2(limit) + limit;
}

int target(int n)
{
    int (*helper)(int) = other;
    return viah(n) + helper(n);
}

int sizes(int n)
{
    int garr = 1;
    return szg(garr) + szg(n) + addk(garr);
}

int enumc(int n)
{
    int K = 100;
    return addk(n) + K;
}

int main(void)
{
    printf("%d\n", macro(5));
    printf("%d\n", target(2));
    printf("%d\n", sizes(3));
    printf("%d\n", enumc(4));
    return 0;
}
