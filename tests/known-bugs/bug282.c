/* BUG-282: `typedef` after the type name is rejected. */
#include <stdio.h>
#include <stdint.h>
int16_t typedef T;
int main(void)
{
    int16_t typedef U;
    T a = 3;
    U b = 4;
    printf("%d\n", a + b);
    return 0;
}
