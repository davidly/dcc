/*
 * tinlcap5.c - regression test: an inlined callee that reads a global whose
 * name is 55..63 characters long (the MIR instruction name field holds 63)
 * still binds to the global when a caller declares a same-named local, and
 * compiles when it does not. Each callee has a "hide" caller (a local of the
 * global's name in the caller scope, which must not capture the callee's
 * read) and a "sib" caller (the local lives in a closed sibling block, so
 * nothing is captured). The long names are macros so every use spells the
 * same name. Expected output comes from the host compiler.
 */
#include <stdio.h>

#define N55 Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
#define N56 Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
#define N58 Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
#define N62 Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
#define N63 Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx

int N55 = 3;
int N56 = 4;
int N58 = 5;
int N62 = 6;
int N63 = 7;

static inline int rd55(int x)
{
    return x + N55;
}

static inline int rd56(int x)
{
    return x + N56;
}

static inline int rd58(int x)
{
    return x + N58;
}

static inline int rd62(int x)
{
    return x + N62;
}

static inline int rd63(int x)
{
    return x + N63;
}

static inline int wr58(int x)
{
    N58 += x;
    return N58;
}

static int hide55(int n)
{
    int N55 = 100;
    return rd55(n) + N55;
}

static int hide56(int n)
{
    int N56 = 100;
    return rd56(n) + N56;
}

static int hide58(int n)
{
    int N58 = 100;
    return rd58(n) + N58;
}

static int hide62(int n)
{
    int N62 = 100;
    return rd62(n) + N62;
}

static int hide63(int n)
{
    int N63 = 100;
    return rd63(n) + N63;
}

static int hidewr(int n)
{
    int N58 = 100;
    int r = wr58(n);
    return r + N58;
}

static int sib55(int n)
{
    int r = 0;
    {
        int N55 = 100;
        r = N55;
    }
    return r + rd55(n);
}

static int sib56(int n)
{
    int r = 0;
    {
        int N56 = 100;
        r = N56;
    }
    return r + rd56(n);
}

static int sib58(int n)
{
    int r = 0;
    {
        int N58 = 100;
        r = N58;
    }
    return r + rd58(n);
}

static int sib62(int n)
{
    int r = 0;
    {
        int N62 = 100;
        r = N62;
    }
    return r + rd62(n);
}

static int sib63(int n)
{
    int r = 0;
    {
        int N63 = 100;
        r = N63;
    }
    return r + rd63(n);
}

int main(void)
{
    int a55 = hide55(1), a56 = hide56(2), a58 = hide58(3);
    int a62 = hide62(4), a63 = hide63(5);
    int aw = hidewr(6);
    int b55 = sib55(1), b56 = sib56(2), b58 = sib58(3);
    int b62 = sib62(4), b63 = sib63(5);

    printf("hide %d %d %d %d %d %d\n", a55, a56, a58, a62, a63, aw);
    printf("sib %d %d %d %d %d\n", b55, b56, b58, b62, b63);
    printf("globals %d %d %d %d %d\n", N55, N56, N58, N62, N63);
    return 0;
}
