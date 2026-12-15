#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

static uint16_t g(int n, ...)
{
    va_list ap;

    va_start(ap, n);
    return (uint16_t)va_arg(ap, int);
}

static int h(int n, ...)
{
    va_list ap;

    va_start(ap, n);
    return (char)va_arg(ap, int);
}

int main(void)
{
    printf("%d\n", (int)g(1, 7));
    printf("%d\n", h(1, 9));
    return 0;
}
