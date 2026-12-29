/* BUG-367: a parameter that is an array of pointers to rows steps by a row. */
#include <stdint.h>
#include <stdio.h>
int16_t a[4][3] = { { 0, 1, 2 }, { 10, 11, 12 }, { 20, 21, 22 }, { 30, 31, 32 } };
int16_t (*table[2])[3];
int same(int16_t (*p[2])[3], int i) { return p[i] == a + 2; }
int step(int16_t (*p[])[3]) { p++; return p == table + 1; }
int main(void)
{
    table[0] = a;
    table[1] = a + 2;
    printf("%d %d %d\n", same(table, 0), same(table, 1), step(table));
    return 0;
}
