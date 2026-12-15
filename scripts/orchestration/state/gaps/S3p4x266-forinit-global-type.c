#include <stdio.h>
#include <stdint.h>
/* S3p4x266: NO inline callee involved (parent 59a533a0 too): a for-init variable (`int16_t v`) that shadows a
 * file-scope object of a different type (`int16_t v[4]`) takes the global's type in the loop body: v++ strides by
 * 2 and `r + v` scales, the loop then runs forever / gives wrong sums.  Expected (clang): 13   dcc: 2 */
int16_t v[4] = { 1, 2, 3, 4 };
int f(int n)
{
    int r = 0;
    r = (r + v[1]) & 0x3fff;
    for (int16_t v = 0; v < 2; v++) {
        r = (r + n) & 0x3fff;
        r = (r + v) & 0x3fff;
    }
    return r;
}
int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
