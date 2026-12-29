/* BUG-368: p, declared after f in one declaration, steps by a row. */
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
int16_t a[12];
int16_t (*f)(row *), *p;
int main(void)
{
    int k = 2;
    p = a;
    p += k;
    printf("%d\n", (int)((char *)p - (char *)a));
    return 0;
}
