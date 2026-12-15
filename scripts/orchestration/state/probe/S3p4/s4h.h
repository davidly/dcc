/* static inline callee defined in a header */
#ifndef S4H_H
#define S4H_H
int hg = 11;
static inline int hadd(int x)
{
    return x + hg;
}
static inline int hptr(int *q)
{
    int *hg2 = q + 1;
    return *hg2 + hg;
}
#endif
