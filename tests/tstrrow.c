/* A string literal fills the innermost row of a character array with three or
 * more dimensions, also where the braces around it are left out. */
#include <stdio.h>
#include <stdint.h>

struct S { int8_t k; char m[2][2][3]; int8_t z; };

#define A { "ab", "cd", "ef" }
#define B { [1] = "ab", "cd" }
#define C { [0][1] = "ab", "cd", { "ef" } }
#define D { { "ab", "cd" }, "ef", { 'g', 'h' } }
#define E { 1, "ab", "cd", { { "ef" } }, 2 }
#define F { 'a', 'b', 'c', 0, "de", "fg" }

static void show(const char *p, int n)
{
    int i;

    for (i = 0; i < n; i++)
        printf("%c", p[i] ? p[i] : '.');
    printf("\n");
}

#define ALL \
    show(a[0][0], sizeof a); show(b[0][0], sizeof b); show(c[0][0], sizeof c); \
    show(d[0][0], sizeof d); show(e.m[0][0], sizeof e.m); show(f[0][0], sizeof f); \
    printf("%d %d\n", e.k, e.z)

char a[2][2][4] = A, b[2][2][4] = B, c[2][2][4] = C, d[2][2][4] = D, f[][2][4] = F;
struct S e = E;

static void fixed(void)
{
    static char a[2][2][4] = A, b[2][2][4] = B, c[2][2][4] = C, d[2][2][4] = D, f[][2][4] = F;
    static struct S e = E;

    ALL;
}

static void automatic(void)
{
    char a[2][2][4] = A, b[2][2][4] = B, c[2][2][4] = C, d[2][2][4] = D, f[2][2][4] = F;
    struct S e = E;

    ALL;
}

int main(void)
{
    ALL;
    fixed();
    automatic();
    return 0;
}
