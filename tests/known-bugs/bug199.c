/* BUG-199: a row pointer (`int16_t (*rp)[3]`) advanced with `rp++` reads the
 * wrong element through `(*rp)[2]`, even at function scope (BUG-177 is the
 * nested-block form). */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int16_t m[2][3];
    int16_t (*rp)[3] = m;
    int r = 0;

    m[0][1] = 2;
    m[1][2] = 6;
    r += (*rp)[1];
    rp++;
    r += (*rp)[2];
    printf("%d\n", r);
    return 0;
}
