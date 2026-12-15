#include <stdio.h>
#include <stdint.h>

typedef int16_t (*fn_t)(int16_t);

static int16_t twice(int16_t v) { return (int16_t)(v * 2); }

int main(void)
{
    fn_t fp = twice;
    int16_t r = (*&fp)(7);

    printf("%d\n", (int)r);
    return 0;
}
