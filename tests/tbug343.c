/* BUG-343: an enumerator of a static inline function measures or uses the name
 * that it hides. */
#include <stdint.h>
#include <stdio.h>

int8_t z[3];
enum { k = 5 };

static inline int size(int a)
{
    enum { z = (int)sizeof z + 1 };

    return a * z;
}

static inline int again(int a)
{
    enum { k = k + 1, m = k * 2 };

    return a + k * 100 + m;
}

static inline int twice(int a)
{
    enum { z = sizeof z };
    int8_t x[z + k];

    x[0] = (int8_t)a;
    return (int)sizeof x + x[0];
}

int main(void)
{
    z[0] = 1;
    printf("%d %d %d\n", size(2), size(3), again(1));
    printf("%d %d %d\n", twice(1), k, z[0]);
    return 0;
}
