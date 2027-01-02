/* BUG-435: a call through a pointer from a reversed subscript of an array of pointers. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*Fp)(int16_t);

static int16_t f1(int16_t x) { return x * 7; }
static int16_t f2(int16_t x) { return x * 14; }

Fp fa[2] = { f1, f2 };
Fp *fb[2] = { fa, fa };
Fp *(*g[2])[2] = { &fb, &fb };

int main(void)
{
    printf("%d\n", (*(*1[g])[1][0])(4));
    return 0;
}
