/* BUG-387: a global that is tested several times stays in BC where BC is free,
 * also before a variable shift and a call of the runtime that does not read
 * it. A function that has the name of a runtime entry gets its argument. */
#include <stdint.h>
#include <stdio.h>

int16_t g = 3, n = 1, x;
uint16_t u = 500;
int32_t l = 7;
signed char b[2] = { 65, 2 };

#ifdef _DCC_
extern int __fastcall _pchr(int a);
extern int __fastcall _real(int a);
#asm
__pchr:
        inc hl
        ret
__real:
        inc hl
        inc hl
        ret
#endasm
#else
static int next(int a) { return a + 1; }
static int after(int a) { return a + 2; }
#define _pchr next
#define _real after
#endif

void shift(int16_t k) { k = k + g; k = k ^ g; k = k + g; k = k ^ g; k = k + g; x = k; u = u >> n; }
void multiply(int16_t k) { k = k + g; k = k ^ g; k = k + g; k = k ^ g; k = k + g; x = k; l = l * l; }

int main(void)
{
    signed char c[2];
    int16_t i;

    for (i = 0; i < 3; ++i)
        shift(i);
    printf("%d %u\n", x, u);
    for (i = 0; i < 2; ++i)
        multiply(i);
    printf("%d %ld\n", x, (long)l);
    c[0] = b[0];
    c[1] = b[1];
    printf("%d\n", _pchr(c[0]));
    printf("%d\n", _pchr(c[1]));
    printf("%d\n", _real(c[0]));
    printf("%d\n", _real(c[1]));
    return 0;
}
