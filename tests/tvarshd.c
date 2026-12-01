/* A block local that hides an aggregate still has its own variadic ABI. */
#include <stdarg.h>
#include <stdio.h>

struct record {
    int first;
    int second;
    int third;
};

static struct record item = { 11, 22, 33 };

static void report(int tag, ...)
{
    va_list ap;
    int value;
    int marker;

    va_start(ap, tag);
    value = va_arg(ap, int);
    marker = va_arg(ap, int);
    va_end(ap);
    printf("%d %d\n", value, marker);
}

static struct record collect(int tag, ...)
{
    va_list ap;
    struct record out;

    va_start(ap, tag);
    out.first = va_arg(ap, int);
    out.second = va_arg(ap, int);
    va_end(ap);
    out.third = tag;
    return out;
}

int main(void)
{
    printf("%d\n", item.third);
    {
        signed char item = -7;
        report(0, item, 1234);
    }
    {
        unsigned char item = 249;
        struct record out;

        out = collect(9, item, 2345);
        printf("%d %d %d\n", out.first, out.second, out.third);
    }
    return 0;
}
