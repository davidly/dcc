/* BUG-310, BUG-313: sizeof of a wide string and of a dereferenced array of
 * pointers or variable-length array. */
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

static int8_t w[sizeof L"abc" / sizeof(wchar_t)];

static int rows(int16_t n)
{
    int32_t v[n][5];
    int8_t *r[n][4];
    int32_t x[n][2][3];
    int8_t c[sizeof **x];

    v[0][0] = 1;
    r[0][0] = 0;
    x[0][0][0] = c[0] = 0;
    return (int)(sizeof *v + sizeof *r / sizeof **r + sizeof c + sizeof *x) + (int)v[0][0] + (r[0][0] == 0);
}

int main(void)
{
    char *n[3] = { "a", "b", "c" };
    int8_t k[sizeof n / sizeof *n];
    struct { int32_t *p[4]; } s;

    s.p[0] = 0;
    k[0] = 1;
    printf("%d %d %d\n", (int)sizeof w, (int)(sizeof L"ab" / sizeof(wchar_t)), (int)(sizeof "ab" / sizeof(char)));
    printf("%d %d %d\n", (int)(sizeof n / sizeof *n), (int)sizeof k, (int)(sizeof s.p / sizeof *s.p));
    printf("%d %s %d\n", rows(3), n[2], k[0] + (s.p[0] == 0));
    return 0;
}
