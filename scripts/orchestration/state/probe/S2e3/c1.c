extern int g[4];
int use(int x);
typedef int (*row3)[3];
typedef int *ip;
int main(void)
{
    int r = 0;
    {
        int m[2][3];
        int (*pr)[3] = m;
        volatile int *pv = g;
        int *volatile vp = g;
        const int *cp = g;
        int *const kp = g;
        ip tp = g;
        row3 tr = m;
        int *ap[2];
        int (*fp)(int) = use;
        int *a = g, b[3], **q = &a;
        ap[0] = a; b[0] = 1;
        r += pr[0][0] + *pv + *vp + *cp + *kp + *tp + tr[0][0] + *ap[0] + fp(1) + **q + b[0];
    }
    return r;
}
