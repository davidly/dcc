#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

static int32_t m1(int32_t n, ...)
{
    int32_t a = 0;
    if (n) {
        va_list ap;
        va_start(ap, n);
        a = va_arg(ap, int32_t);
        a += va_arg(ap, int32_t);
        va_end(ap);
    }
    return a;
}

int main(void)
{
    printf("%ld\n", (long)m1(1L, 3L, 4L));
    return 0;
}
