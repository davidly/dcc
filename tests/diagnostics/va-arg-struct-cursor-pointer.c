#include <stdarg.h>

struct S { long a; int b; };

int f(int n, ...)
{
    va_list ap;
    va_list *q = &ap;
    va_start(ap, n);
    struct S s = va_arg(*q, struct S);
    return (int)s.a;
}
