#include <stdint.h>
#include <stdio.h>
typedef int32_t vec[4];
int main(void)
{
    vec v4;
    vec *pv = &v4;
    int i;
    for (i = 0; i < 4; i++)
        (*pv)[i] = i * 3;
    printf("%d\n", (*pv)[3] + v4[2]);
    return 0;
}
