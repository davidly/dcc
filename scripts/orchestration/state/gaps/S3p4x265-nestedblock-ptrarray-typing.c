#include <stdio.h>
#include <stdint.h>
/* S3p4x265: NO inline callee involved (so independent of S3p4, present on the parent 59a533a0): a nested-block local
 * that shadows a file-scope object declared as an array of pointers (`w`) or a pointer to array (`v`) is typed
 * with the global's dimension information in the caller's own expressions (r * 3 + *v is scaled like a pointer to
 * a row; w[0] + w[2] treated as pointer arithmetic).  Expected (clang): 73 61 16   dcc: 118 115 16 */
static int16_t s1[3] = { 7, 8, 9 };
int16_t (*v)[3] = &s1;
int16_t *w[2] = { s1, s1 + 1 };
int f2(int n)
{
    int r = 5;
    {
        int16_t *v = &s1[2];
        r = (r * 3 + *v) & 0x3fff;
        r = (r * 3 + n) & 0x3fff;
    }
    return r;
}
int f3(int n)
{
    int r = 5;
    {
        int16_t w[3] = { 2, 2, 3 };
        r = (r * 3 + w[0] + w[2]) & 0x3fff;
        r = (r * 3 + n) & 0x3fff;
    }
    return r;
}
int main(void)
{
    printf("%d %d %d\n", f2(1), f3(1), (int)(*v)[1] + *w[1]);
    return 0;
}
