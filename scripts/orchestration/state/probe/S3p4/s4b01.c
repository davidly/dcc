#include <stdio.h>
/* callee global named like a caller enum constant, typedef, label, struct member and macro */
int ge = 40;
int gt = 41;
int gl = 42;
int gm = 43;
int gk = 44;
static inline int rge(int x) { return x + ge; }
static inline int rgt(int x) { return x + gt; }
static inline int rgl(int x) { return x + gl; }
static inline int rgm(int x) { return x + gm; }
static inline int rgk(int x) { return x + gk; }
struct M { int gm; int pad; };
int fe(int n)
{
    enum { ge = 1000 };
    return rge(n) + ge;
}
int ft(int n)
{
    typedef int gt;
    gt v = 2;
    return rgt(n) + v;
}
int fl(int n)
{
    int r = 0;
    goto gl;
    r = 99;
gl:
    r += rgl(n);
    return r;
}
int fm(int n)
{
    struct M s;
    s.gm = 5;
    s.pad = 6;
    return rgm(n) + s.gm + s.pad;
}
#define gk 7
int fk(int n)
{
    return n + gk;
}
#undef gk
int main(void)
{
    printf("%d %d %d %d %d\n", fe(1), ft(1), fl(1), fm(1), fk(1));
    return 0;
}
