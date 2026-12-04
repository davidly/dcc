/* Regression for Clang-oracle integer seed 2016300. */
/* The aggregate places x at IX+128. Its IY home needs a full address load. */
#include <stdint.h>
#include <stdio.h>

struct Large { unsigned char bytes[124]; };
static struct Large data = {{1}};

static int process(struct Large input, int x)
{
    if (x < -10) return x + 1;
    if (x < -9) return x + 2;
    if (x < -8) return x + 3;
    if (x < -7) return x + 4;
    if (x < -6) return x + 5;
    if (x < -5) return x + 6;
    if (x < -4) return x + 7;
    if (x < -3) return x + 8;
    if (x < -2) return x + 9;
    return x + input.bytes[0];
}

int main(void)
{
    printf("%d\n", process(data, -1));
    return 0;
}
