struct V { int esize; void *v; };
struct V var[4];
static inline void var_set(int vi, int idx, int val)
{
    struct V *vp = &var[vi];
    if (vp->esize == 1) ((signed char *)vp->v)[idx] = (signed char)val;
    else ((int *)vp->v)[idx] = val;
}
int main(void)
{
    int a = 1;
    while (a < 3) {
        var_set(a, 0, a);
        {
            int b = 3;
            a += b;
        }
    }
    return a;
}
