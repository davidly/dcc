/* BUG-445: sizeof a row behind an element of a compound literal. */
#include <stdint.h>
#include <stdio.h>

typedef int8_t (*I)[3];
int8_t g[2][3];

int main(void)
{
    printf("%d\n", (int)sizeof *((I[2]){ g, g + 1 })[1]);
    return 0;
}
