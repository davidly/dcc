#include <stdio.h>
#include <stdint.h>
int main(void)
{
    int16_t a[2][2] = { [1][0] = 3 };
    printf("%d %d\n", (int)a[1][0], (int)a[0][0]);
    return 0;
}
