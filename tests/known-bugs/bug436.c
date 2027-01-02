/* BUG-436: sizeof of `*&` of a string, and of a `?:` between pointers to arrays. */
#include <stdint.h>
#include <stdio.h>

int16_t x[3];
int16_t (*unknown)[] = &x;
int16_t zero;

int main(void)
{
    printf("%d %d\n", (int)sizeof *&"abc", (int)(sizeof *(zero ? unknown : &x) / sizeof x[0]));
    return 0;
}
