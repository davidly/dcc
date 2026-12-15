#include <stdio.h>
#include <stdint.h>
int main(void)
{
    int16_t m[2][3];
    int r = 0;
    m[0][0] = 1; m[0][1] = 2; m[0][2] = 3;
    {
        int16_t (*tr)[3] = m;
        r += tr[0][1];
    }
    printf("%d\n", r);
    return 0;
}
