#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

static int32_t f(int n, ...)
{
    va_list ap;
    int32_t r;
    int32_t s;

    va_start(ap, n);
    r = (uint16_t)va_arg(ap, int32_t);
    s = (char)va_arg(ap, int32_t);
    va_end(ap);
    return r + s;
}

static uint16_t g(int n, ...)
{
    va_list ap;

    va_start(ap, n);
    return (uint16_t)va_arg(ap, int32_t);
}

int main(void)
{
    printf("%d\n", f(2, (int32_t)65537, (int32_t)300));
    printf("%d\n", (int)g(1, (int32_t)65538));
    return 0;
}
