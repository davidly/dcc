/* The va_* builtins need a va_list lvalue: `ap + 1` is not an lvalue and
 * `n` is an int, not a va_list. */
#include <stdarg.h>

int f(int n, ...)
{
    va_list ap;
    int x;

    va_start(ap, n);
    x = va_arg(ap + 1, int);
    x += va_arg(n, int);
    va_end(ap);
    return x;
}
