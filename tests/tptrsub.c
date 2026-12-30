/* BUG-391: a pointer minus the result of a call is a pointer for what follows. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int16_t row[3];
row rows[8], *list[4] = { rows, rows + 1, rows + 2, rows + 3 };
int16_t numbers[9] = { 1, 2, 3, 4, 5, 6 };
int32_t longs[6];
char *words[4];

static int one(void) { return 1; }

int main(void)
{
    row **p = &list[1];
    int16_t *q = numbers + 1;
    int32_t *l = longs + 3;
    char **w = words + 1;

    printf("%d %d\n", (p - one()) + 2 == &list[2], (q - one()) + 4 == numbers + 4);
    printf("%d %d\n", (q - strlen("a")) + 4 == numbers + 4, (w - one()) + 2 == words + 2);
    printf("%d %d\n", l - one() - one() == longs + 1, (l - one())[1] == longs[3]);
    printf("%d %d %d\n", *(q - one() + 1), (q - one())[3], (int)(q - one() - numbers));
    return 0;
}
