/* A static array, or an array of function pointers, whose length only its
 * initializer gives has that length wherever it is declared. A string fills a
 * whole character array, also where the braces around it are left out. */
#include <stdio.h>
#include <stdint.h>
struct P { int16_t a; int8_t s[4]; int32_t l; };
typedef int16_t ROW[3];
static int32_t one(void) { return 1; }
static int32_t two(void) { return 2; }
static void functions(void)
{
    static int32_t (*top[])(void) = { one, two, one };
    int32_t t = (int32_t)(sizeof top / sizeof top[0]) + top[1]();
    int32_t (*a0[])(void) = { one, two, one };
    printf("%ld\n", (long)t);
    t = (int32_t)(sizeof a0 / sizeof a0[0]) + a0[1]();
    printf("%ld\n", (long)t);
    { static int32_t (*f[])(void) = { one, two, one }; t = (int32_t)(sizeof f / sizeof f[0]) + f[1](); }
    printf("%ld\n", (long)t);
    { int32_t (*f[])(void) = { one, two, one }; t = (int32_t)(sizeof f / sizeof f[0]) + f[1](); }
    printf("%ld\n", (long)t);
}

struct N { char s[6]; int16_t v; };
struct K { char s[2]; int8_t w[2]; int8_t z; };
struct Q { int8_t k; char s[2][4]; struct N n; };
union U { char s[4]; int32_t l; };
struct T { const char *s; int16_t v; };
#define LEN(x) (int)(sizeof x / sizeof x[0])
static void strings(void)
{
    {
        static struct N a[] = { "red", 1, "green", 2, "blue", 3 };
        static struct N b[] = { [1] = "ab", 5, "cd", 6 };
        static struct N c[] = { { "a", 1 }, "b", 2, { "c" } };
        static struct K d[] = { "a", 1, 2, 3, "b", { 4, 5 }, 6 };
        static struct Q e[] = { 1, "ab", "cd", "ef", 5, 2, "g", "h", "i", 6 };
        static union U f[] = { "abc", "de", "f" };
        static struct T g[] = { "a", 1, "b", 2 };
        static struct N h[][2] = { "a", 1, "b", 2, "c", 3 };
        printf("%d %d %d %d %d %d %d %d\n", LEN(a), LEN(b), LEN(c), LEN(d), LEN(e), LEN(f), LEN(g), LEN(h));
        printf("%s %d %s %d %s %d %d %s %d %s %s %d\n", a[2].s, a[2].v, b[2].s, b[2].v, c[1].s, c[1].v,
               d[1].z, e[1].s[1], e[1].n.v, f[1].s, h[1][0].s, h[1][0].v);
    }
    {
        struct N a[] = { "red", 1, "green", 2, "blue", 3 };
        struct N b[] = { [1] = "ab", 5, "cd", 6 };
        struct N c[] = { { "a", 1 }, "b", 2, { "c" } };
        struct K d[] = { "a", 1, 2, 3, "b", { 4, 5 }, 6 };
        struct Q e[] = { 1, "ab", "cd", "ef", 5, 2, "g", "h", "i", 6 };
        union U f[] = { "abc", "de", "f" };
        struct T g[] = { "a", 1, "b", 2 };
        struct N h[][2] = { "a", 1, "b", 2, "c", 3 };
        printf("%d %d %d %d %d %d %d %d\n", LEN(a), LEN(b), LEN(c), LEN(d), LEN(e), LEN(f), LEN(g), LEN(h));
        printf("%s %d %s %d %s %d %d %s %d %s %s %d\n", a[2].s, a[2].v, b[2].s, b[2].v, c[1].s, c[1].v,
               d[1].z, e[1].s[1], e[1].n.v, f[1].s, h[1][0].s, h[1][0].v);
    }
}

int main(void)
{
    static int16_t top[] = { 1, 2, 3 };
    int32_t t = (int32_t)sizeof top;
    { static int16_t x[] = { 1, 2, 3, 4, 5, 6 }; t = t * 3 + (int32_t)sizeof x + (int32_t)(sizeof x / sizeof x[0]) + x[5]; }
    printf("%ld\n", (long)t);
    { static int16_t x[][3] = { { 1, 2, 3 }, { 4 }, { 5, 6 } }; t = t * 3 + (int32_t)(sizeof x / sizeof x[0]) + (int32_t)sizeof x + x[2][1] + x[2][2]; }
    printf("%ld\n", (long)t);
    { static int16_t x[][3] = { 1, 2, 3, 4 }; t = t * 3 + (int32_t)sizeof x + x[1][0] + x[1][2]; }
    printf("%ld\n", (long)t);
    { static char s[] = "hello", b[] = { "abc" }; t = t * 3 + (int32_t)sizeof s + (int32_t)sizeof b + s[5] + b[2]; }
    printf("%ld\n", (long)t);
    { static const char *n[] = { "a", "bc", "def" }; t = t * 3 + (int32_t)(sizeof n / sizeof n[0]) + n[2][1]; }
    printf("%ld\n", (long)t);
    { static struct P p[] = { { 1, "ab", 3 }, { 4, { 5, 6 }, 7 } }; t = t * 3 + (int32_t)(sizeof p / sizeof p[0]) + (int32_t)p[1].l + p[0].s[1]; }
    printf("%ld\n", (long)t);
    { static ROW r[] = { { 1, 2, 3 }, { 4, 5, 6 } }; t = t * 3 + (int32_t)sizeof r + r[1][2]; }
    printf("%ld\n", (long)t);
    { static int16_t d[] = { [4] = 9, [1] = 2 }; t = t * 3 + (int32_t)sizeof d + d[4] + d[1]; }
    printf("%ld\n", (long)t);
    { static int32_t (*f[])(void) = { 0, 0, 0 }; t = t * 3 + (int32_t)(sizeof f / sizeof f[0]) + (f[1] == 0); }
    printf("%ld\n", (long)t);
    { static char w[][4] = { "ab", "cde", "f" }; t = t * 3 + (int32_t)sizeof w + (int32_t)(sizeof w / sizeof w[0]) + w[1][2]; }
    printf("%ld\n", (long)t);
    for (int8_t i = 0; i < 2; i++) { static int8_t c[] = { 1, 2 }; c[1]++; t += (int32_t)sizeof c + c[1]; }
    printf("%ld\n", (long)t);
    functions();
    strings();
    return 0;
}
