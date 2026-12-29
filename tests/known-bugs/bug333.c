/* BUG-333: callees that choose or address a function pointer are rejected. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*F)(int16_t);
int16_t dbl(int16_t a) { return (int16_t)(a * 2); }
F t[2] = { dbl, dbl };

int main(void)
{
    int16_t z = 1;

    printf("%d\n", (*(z ? &t[0] : &t[1]))(5));
    printf("%d\n", (*(*&t))(5));
    printf("%d\n", (&**dbl)(5));
    return 0;
}
