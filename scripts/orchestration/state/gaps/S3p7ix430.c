#include <stdint.h>
#include <stdio.h>

/* S3p7ix430 (same class as S3p4x266): a for-init variable (`int8_t gv`) that shadows a file-scope
 * scalar of another width (`int32_t gv`) keeps reading the loop variable at the wrong width
 * (parent 0d77ec67 and the flip reference alike). Expected (clang): ffe35cc0   dcc: 00020000 */
static int32_t gv = 100000L;

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

int main(void)
{
    uint32_t h = 0;

    for (int8_t gv = -2; gv < 3; gv++)
        h = step(h, gv);
    printf("%08lx\n", (unsigned long)h);
    return 0;
}
