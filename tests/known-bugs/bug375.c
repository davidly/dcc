/* BUG-375: a register int is kept in a byte although a write to it does not
 * fit: the proof skips the writes it does not know, keeps what it knew of a
 * name across branches and trusts the size of other names. */
#include <stdio.h>
static int in_do(void) { register int r; do { r = 300; } while (0); return r; }
static int in_comma(void) { register int r; r = 1, r = 301; return r; }
static int divided(void)
{
    register int r;
    int x, y;

    x = 5000;
    y = 9;
    r = x / y;
    return r;
}
static int hidden(void) { register int r; int m; m = 9; { int m = 3; r = m - 5; } return r; }
int main(void)
{
    printf("%d %d %d %d\n", in_do(), in_comma(), divided(), hidden());
    return 0;
}
