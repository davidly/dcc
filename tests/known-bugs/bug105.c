/* BUG-105: a local struct with a two-dimensional char member initialised with
 * plain string rows stores the string addresses in the member instead of the
 * characters. The file-scope form and the braced rows are correct. */
#include <stdio.h>
#include <stdint.h>

struct S {
    char m[2][3];
    int16_t x;
};

int main(void)
{
    struct S s = { {"ab", "cd"}, 7 };

    printf("%d %d %d\n", s.m[0][0], s.m[1][0], (int)s.x);
    return 0;
}
