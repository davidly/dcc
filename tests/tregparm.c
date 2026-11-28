/* A byte parameter that is stored to has no rematerialized copy, but when
 * its regional home is its own frame slot its MIR_PARAM loads nothing. The
 * regional plan still marked the parameter's register valid, so the spill
 * at the end of the call-free region wrote that stale register (here C,
 * left at 1 by the caller) over the argument (clang-oracle-fuzz seeds
 * 5000392 and 5000834 under DCC_MIR_PREFER_REGIONAL=1). */
#include <stdio.h>
#include <stdarg.h>

static unsigned long vtail(const char *fmt, va_list ap)
{
    unsigned long h = 7;

    while (*fmt) {
        switch (*fmt++) {
        case 'i': h = h * 31u + (unsigned long)(long)va_arg(ap, int); break;
        default:  h = h * 31u + va_arg(ap, unsigned long); break;
        }
    }
    return h;
}

static unsigned long vmix(const char *fmt, ...)
{
    va_list ap;
    unsigned long h;

    va_start(ap, fmt);
    h = vtail(fmt, ap);
    va_end(ap);
    return h;
}

static unsigned short h0(unsigned char x0, short x1, char x2);
static unsigned short (*h0_p)(unsigned char, short, char) = h0;

static unsigned short h0(unsigned char x0, short x1, char x2)
{
    if (vmix("iLi", x2, 1UL, 1)) {
    } else {
        x2 = 1;
    }
    return --x2;
}

static short g;

static void f2(void)
{
    long l1 = h0((unsigned short)1, (unsigned long)1, (unsigned long)0);

    g = (short)l1;
}

int main(void)
{
    unsigned char i;
    unsigned short sum = 0;

    f2();
    printf("%d %d\n", g, (int)(h0_p != 0));
    for (i = 3; i < 60; i += 19)
        sum = (unsigned short)(sum * 7 + h0(i, (short)(i * 3), (char)(i - 3)));
    printf("%u %u\n", sum, h0_p(9, 9, (char)65));
    return 0;
}
