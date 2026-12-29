/* BUG-308: ++ and -- have the type of their operand. */
#include <stdint.h>
#include <stdio.h>

struct S { int8_t c; uint16_t w; int32_t l; int8_t a[3]; };

int main(void)
{
    int8_t c = 3;
    uint8_t u = 255;
    int16_t w = 7;
    int32_t l = 9;
    float f = 1.5f;
    struct S s = { 1, 2, 3, { 4, 5, 6 } };
    int8_t *p = s.a;
    int8_t v[sizeof ++c];
    int16_t *q = &w;

    printf("%d %d %d %d\n", (int)sizeof ++c, (int)sizeof --c, (int)sizeof c++, c);
    printf("%d %d %d %d\n", (int)sizeof ++u, (int)sizeof ++w, (int)sizeof --l, (int)sizeof ++f);
    printf("%d %d %d\n", (int)sizeof ++s.c, (int)sizeof ++s.l, (int)sizeof --s.a[1]);
    printf("%d %d %d\n", (int)sizeof ++*p, (int)sizeof *++p, (int)sizeof ++*q);
    printf("%d %d\n", (int)sizeof v, (int)sizeof (++c, u));
    printf("%d\n", (int)sizeof (c + 1) == (int)sizeof (int));
    printf("%d %d", ++u, ++c);
    printf(" %d\n", u - 1);
    return 0;
}
