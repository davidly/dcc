#include <stdio.h>
#include <stdint.h>
struct M { char m[2][3]; int16_t x; };
struct M gt1 = { {{"ab"}, {"cd"}}, 7 };
int main(void)
{
    printf("%s\n", gt1.m[0]);
    printf("%d\n", gt1.m[1][0]);
    printf("%d %d\n", gt1.m[1][0], gt1.x);
    return 0;
}
