/* Check that a discarded call returning a struct or union still passes its hidden result pointer. */
#include <stdint.h>
#include <stdio.h>

struct pair { int16_t lo; int16_t hi; };
struct big { int32_t a; int32_t b; int8_t c; };
union word { int32_t l; uint8_t b[4]; };

static struct pair pair_value = { 1, 2 };
static struct big big_value = { 3, 4, 5 };
static uint8_t seen[8];

static struct pair pair_call(uint16_t slot)
{
    seen[slot & 7] = 1;
    return pair_value;
}

static struct big big_call(void)
{
    seen[3] = 1;
    return big_value;
}

static union word union_call(int step)
{
    union word w;

    seen[4] = (uint8_t)step;
    w.l = 0x01020304L;
    return w;
}

static int discarded(int n)
{
    int local = n;
    struct pair keep = { 9, 9 };

    pair_call(1);
    big_call();
    (void)union_call(7);
    pair_call(5);
    for (pair_call(6); local < n + 1; ++local)
        big_call();
    local = (pair_call(0), local + 1);
    return local + keep.lo + keep.hi;
}

int main(void)
{
    int i;

    printf("%d\n", discarded(10));
    for (i = 0; i < 8; i++)
        printf("%d ", seen[i]);
    printf("\n");
    return 0;
}
