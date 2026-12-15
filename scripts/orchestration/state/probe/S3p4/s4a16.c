#include <stdio.h>
/* byte-predicate and boolean-leaf auto-inline candidates with colliding caller locals */
int flag;
static int isdig(unsigned char c, unsigned char lo, unsigned char hi)
{
    if (c >= lo && c <= hi)
        return 1;
    return 0;
}
static int on(void)
{
    if (flag == 1)
        return 1;
    return 0;
}
int run(unsigned char c)
{
    unsigned char lo = 'a';
    int flag = 5;
    int r = isdig(c, lo, 'z');
    return r + on() + flag;
}
int main(void)
{
    flag = 1;
    printf("%d %d\n", run('q'), run('Q'));
    return 0;
}
