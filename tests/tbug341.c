/* BUG-341: a pointer set once to the address of a local that hides an array. */
#include <stdint.h>
#include <stdio.h>

int8_t z[3] = { 1, 2, 3 };
int32_t w[2] = { 70000, 80000 };

static int param(int z)
{
    int *p = &z;

    return *p;
}

static int32_t wide(void)
{
    int32_t w = 90000;
    int32_t *p;

    p = &w;
    *p += 1;
    return *p + w;
}

int main(void)
{
    int8_t (*whole)[3] = &z;
    int32_t (*all)[2] = &w;

    {
        int z = 4;
        int *p = &z;

        *p += 1;
        printf("%d %d\n", *p, z);
    }
    {
        const char *z = "ab";
        const char **p = &z;

        printf("%s %c\n", *p, **p);
    }
    printf("%d %ld\n", param(6), (long)wide());
    printf("%d %d %ld\n", (*whole)[1], **whole, (long)(*all)[1]);
    return 0;
}
