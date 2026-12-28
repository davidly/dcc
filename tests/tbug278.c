/* BUG-278: the initializer of an array that hides a volatile variable of an
 * outer block is also stored over that variable and the return address. */
#include <stdint.h>
#include <stdio.h>

uint16_t gw = 7;

static void f(void)
{
    {
        {
            volatile int32_t x = gw;
            {
                uint8_t x[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
            }
        }
    }
}

int main(void)
{
    f();
    printf("ok\n");
    return 0;
}
