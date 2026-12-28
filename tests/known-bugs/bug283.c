/* BUG-283: a struct defined in sizeof in an initializer is unknown to the frame
 * scan, so the next declaration that uses it is rejected. */
#include <stdio.h>
#include <stdint.h>
int main(void)
{
    int16_t x = sizeof(struct M { int16_t a, b; });
    struct M m = { 1, 2 };

    printf("%d %d\n", x, m.b);
    return 0;
}
