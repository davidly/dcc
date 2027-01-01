/* An inline function with a parameter `p[][n]` whose row length is another
 * parameter (BUG-410). */
#include <stdio.h>
#include <stdint.h>

static int16_t m[3][4] = { { 0, 1, 2, 3 }, { 10, 11, 12, 13 }, { 20, 21, 22, 23 } };
static char c[2][5] = { "abcd", "efgh" };

static inline int last(int n, int16_t p[][n]) { return p[1][n - 1]; }
static inline int at(int n, char p[][n], int i, int j) { return p[i][j]; }
static inline void put(int n, int16_t p[][n], int i, int v) { p[i][1] = v; }

int main(void)
{
    int16_t a[2], i;

    a[0] = 1;
    a[1] = 2;
    printf("%d %d %d\n", last(4, m), last(2, m), last(a[1] + 2, m));
    for (i = 0; i < 2; ++i)
        printf("%c%c\n", at(5, c, i, 1), at(5, c, i, i + 2));
    put(4, m, 2, 99);
    put(4, m, a[0], 98);
    printf("%d %d %d\n", m[2][1], m[1][1], a[0]);
    return 0;
}
