/* Scope shapes for the per-function local declaration records: every
 * declaration shadows an outer one of the same name, so a wrong scope end or a
 * wrong identity changes the printed value. The output is the same under a host
 * C compiler. */
#include <stdint.h>
#include <stdio.h>

#define BLOCK { int32_t v = 7; r += v; }
#define DECL_V(n) int32_t v = n

enum { E = 1000 };
static int32_t gv = 5;

static int32_t macro_braces(void)
{
    int32_t r = 0;
    int32_t v = 1;

    BLOCK
    r += v;
    { DECL_V(2); r += v; }
    return r;
}

static int32_t include_braces(void)
{
    int32_t r = 0;
    int32_t v = 3;

#include "ts3p1.h"
    r += v;
    return r;
}

static int32_t unbraced_for(void)
{
    int32_t r = 0;
    int32_t i = 100;
    int32_t j;

    for (int32_t i = 0; i < 3; i++)
        for (int32_t j = 0; j < 2; j++)
            r += i * 10 + j;
    for (j = 0; j < 2; j++)
        r += i;
    for (int32_t i = 5; i < 7; i++) { int32_t i2 = i * 2; r += i2; }
    return r + i;
}

static int32_t labels_cases(int n)
{
    int32_t r = 0;
    int32_t v = 1;

    switch (n) {
    case 0: { int32_t v = 10; r += v; break; }
    case 1: { int32_t v = 20; r += v; } /* fall through */
    case 2: r += v; break;
    default: { int32_t v = 40; r += v; }
    }
again:
    if (r < 25) {
        int32_t v = 5;
        r += v;
        goto again;
    }
    return r + v;
}

static int32_t dead_spans(int n)
{
    int32_t r = 0;
    int32_t v = 1;

    if (0) { int32_t v = 99; r += v; }
    if (0)
        r += 1000;
    else { int32_t v = 2; r += v; }
    if (n) { int32_t v = 3; r += v; } else { int32_t v = 4; r += v; }
    return r + v;
}

static int32_t enum_in_block(int n)
{
    int32_t r = 0;
    int k;

    for (k = 0; k < 2; k++) {
        enum { E = 5, F };
        r += E + F + k;
    }
    { enum { E = 20 }; r += E + n; }
    return r + E;
}

static int32_t stmt_expr_and_goto(int n)
{ {
    int32_t r = 0;
    int32_t v = 2;

    if (n > 100)
        goto over;
    {
        int32_t w = 4;
        r += w;
    }
over:
    r += v;
    {
        int32_t v = 8;
        r += v;
    }
    return r;
}

static int32_t storage_in_blocks(int n)
{
    int32_t r = 0;

    {
        static int32_t gv = 100;
        typedef int16_t T;
        struct S { T a; int32_t b; } s;
        s.a = 3;
        s.b = ++gv;
        r += s.a + s.b;
    }
    {
        extern int32_t gv;
        typedef int32_t T;
        T t = gv + n;
        r += t;
    }
    { struct S { int32_t a, b, c; } s = { 1, 2, 3 }; r += s.a + s.b + s.c; }
    { struct S { int16_t a; } s = { 9 }; r += s.a; }
    return r;
}

static int32_t kr_function(a, b)
    int32_t a;
    int32_t b;
{
    int32_t r = a;

    { int32_t a = b * 2; r += a; }
    return r + a;
}

static int32_t same_name_everywhere(int32_t gv)
{
    int32_t r = gv;

    { int32_t gv = 100; r += gv; { int32_t gv = 1000; r += gv; } r += gv; }
    r += gv;
    for (int32_t gv = 0; gv < 2; gv++) r += gv * 5;
    return r;
}

int main(void)
{
    printf("%ld\n", (long)macro_braces());
    printf("%ld\n", (long)include_braces());
    printf("%ld\n", (long)unbraced_for());
    printf("%ld %ld %ld\n", (long)labels_cases(0), (long)labels_cases(1), (long)labels_cases(7));
    printf("%ld %ld\n", (long)dead_spans(0), (long)dead_spans(1));
    printf("%ld\n", (long)enum_in_block(3));
    printf("%ld %ld\n", (long)stmt_expr_and_goto(0), (long)stmt_expr_and_goto(500));
    printf("%ld\n", (long)storage_in_blocks(4));
    printf("%ld\n", (long)kr_function(3L, 4L));
    printf("%ld\n", (long)same_name_everywhere(9));
    return 0;
}
