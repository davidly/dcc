/* BUG-163: initializers that follow a designated array-member element
 * (`.m[1] = 3, 4`) are rejected with DCC-E1103 "expected '}'", locally and at
 * file scope, for one-dimensional and multi-dimensional members. C continues
 * with the next element of the member (`m[2] = 4`). A brace around the member
 * (`.m = { [1] = 3, 4 }`) works. */
#include <stdio.h>
#include <stdint.h>

struct T {
    int16_t k;
    int16_t m[3];
};

struct T g = { .m[1] = 3, 4, .k = 9 };

int main(void)
{
    struct T t = { .m[1] = 3, 4, .k = 9 };

    printf("%d %d %d %d\n", (int)t.k, (int)t.m[0], (int)t.m[1], (int)t.m[2]);
    printf("%d %d %d %d\n", (int)g.k, (int)g.m[0], (int)g.m[1], (int)g.m[2]);
    return 0;
}
