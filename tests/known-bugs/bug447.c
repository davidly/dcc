/* BUG-447: a value behind a compound literal of typedef'd pointers to arrays. */
#include <stdint.h>
#include <stdio.h>

typedef int8_t (*I)[3];
int8_t g[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };

int main(void)
{
    printf("%d\n", ((I[2]){ g, g + 1 })[1][0][2]);
    return 0;
}
