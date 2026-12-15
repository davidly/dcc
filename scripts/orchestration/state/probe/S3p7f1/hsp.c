#include <stdint.h>
#include <stdio.h>

struct pair { int16_t m; };

static int16_t hsp_twin(int16_t n, struct pair p)
{
    uint8_t q = n;

    q += 4;
    return q;
}

static int16_t hsp_twin2(int16_t n)
{
    uint8_t q = n;

    q += 4;
    return q;
}

int main(void)
{
    struct pair p = { 9 };

    printf("%d %d\n", hsp_twin(2, p), hsp_twin2(5));
    return 0;
}
