/* static inline callees defined in a header; see tinlcap3.c */
#ifndef TINLCAP3_H
#define TINLCAP3_H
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
