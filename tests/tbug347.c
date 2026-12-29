/* BUG-347: nested blocks that reuse a name, and a sibling block that does too. */
#include <stdint.h>
#include <stdio.h>

static int16_t bump(int16_t *p) { return ++*p; }

static void later(int16_t n)
{
    {
        int16_t c;

        c = n;
        { int16_t c; c = n + 4; n += c; }
        printf("%d %d\n", c, n);
    }
    { int16_t c = 2; n = c; }
    printf("%d\n", n);
}

static void earlier(int16_t n)
{
    int16_t i, s = 0;

    for (i = 0; i < 1; i++) { int16_t e = 184; s = e - 184; }
    if (n > 0) {
        int16_t e;

        e = 2;
        switch (n) { case 2: { int16_t e; for (e = 0; e < 5; e++) s += e; } }
        e = (e & 127) + 1;
        printf("%d %d\n", e, s);
    }
}

static void deep(int16_t n)
{
    {
        int32_t c;

        c = n;
        {
            int32_t c;

            c = n + 1;
            { int32_t c; c = n + 2; { int32_t c; c = n + 3; printf("%ld ", (long)c); } printf("%ld ", (long)c); }
            printf("%ld ", (long)c);
        }
        printf("%ld ", (long)c);
    }
    { int32_t c = 9; { int32_t c = 8; printf("%ld ", (long)c); } printf("%ld\n", (long)c); }
}

static void frames(int16_t n)
{
    {
        int32_t d;
        int16_t c;

        d = n * 3;
        c = n + 1;
        {
            int16_t d;

            d = c + n;
            bump(&n);
            { int16_t c; c = d + n; bump(&n); printf("%d %d ", c, d); }
            printf("%d ", d);
        }
        bump(&n);
        printf("%d %ld ", c, (long)d);
    }
    { int16_t c = n; int16_t d = n + 1; bump(&n); printf("%d\n", c + n + d); }
}

static void five(int16_t *p) { *p = 5; }

/* The enclosing variable of the second block is looked up only after its inner
 * one is gone, and may not take over the object that they both can use. */
static void after(int16_t n)
{
    { int16_t a; a = 1; { int16_t a; five(&a); } printf("%d ", a); }
    { int16_t a; a = n; { int16_t a = 58; } int16_t u = a; printf("%d %d\n", a, u); }
}

static void alone(int16_t n)
{
    int16_t a;

    a = n;
    { int16_t a = 58; if (n > 1) { int16_t a = 4; printf("%d ", a); } }
    { int16_t u = a; printf("%d %d\n", a, u); }
}

int main(void)
{
    later(2);
    earlier(2);
    deep(2);
    frames(2);
    after(3);
    alone(3);
    return 0;
}
