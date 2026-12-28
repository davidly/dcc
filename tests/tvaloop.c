/* A va_arg in the initializer of a loop body's declaration runs where it is
 * declared, once for each iteration that reaches it. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

static int32_t sum(const char *fmt, ...)
{
    va_list ap;
    int32_t t = 0;

    va_start(ap, fmt);
    for (; *fmt; fmt++) {
        if (*fmt == 'i')
            t += va_arg(ap, int);
        else {
            int *s = va_arg(ap, int *);
            t += *s;
        }
    }
    va_end(ap);
    return t;
}

static int32_t skip(int n, ...)
{
    va_list ap;
    int32_t t = 0;

    va_start(ap, n);
    while (n-- > 0) {
        int kind = va_arg(ap, int);

        switch (kind) {
        case 1: {
            long v = va_arg(ap, long);
            t += (int32_t)v;
            break;
        }
        default: {
            const char *s = va_arg(ap, const char *);
            t += s[0];
        }
        }
    }
    va_end(ap);
    return t;
}

int main(void)
{
    int a = 70, b = 800;

    printf("%ld\n", (long)sum("i", 5));
    printf("%ld\n", (long)sum("pip", &a, 6, &b));
    printf("%ld\n", (long)sum("ii", 1, 2));
    printf("%ld\n", (long)skip(3, 1, 100000L, 2, "A", 1, 7L));
    return 0;
}
