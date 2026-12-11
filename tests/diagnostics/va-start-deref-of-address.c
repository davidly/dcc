/* va_start needs the last named parameter spelt as an identifier. `*&count`
 * is count (C11 6.5.3.2p3, and GCC and clang accept it) but is still rejected
 * here, as `*count` is, so the fold of `*&x` does not change this diagnostic. */
#include <stdarg.h>

int first(int count, ...)
{
    va_list ap;
    int r;

    va_start(ap, *&count);
    r = va_arg(ap, int);
    va_end(ap);
    return r;
}
