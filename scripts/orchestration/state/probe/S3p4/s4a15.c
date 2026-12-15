#include <stdio.h>
/* sizeof of a parameter and of a global inside an inline body, enumerator use */
enum { K = 5 };
char garr[10];
static inline int szp(short x)
{
    return (int)sizeof(x);
}
static inline int szg(int d)
{
    return (int)sizeof(garr) + d;
}
static inline int addk(int x)
{
    return x + K;
}
int main(void)
{
    char c = 1;
    short s = 2;
    int garr = 1;
    printf("%d %d %d %d %d\n", szp(c), szp(s), szg(garr), addk(c), szg(1));
    /* garr is the caller int local here: sizeof(garr) in szg must still be 10 */
    return 0;
}
