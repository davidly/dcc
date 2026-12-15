/* for-counter narrowing with macro bound and register int i, j */
#define LIM 100
#define IDX(v) v
unsigned char buf[LIM];
int f(int n)
{
    int s = 0;
    {
        for (int i = 0; i < LIM; i++)
            buf[IDX(i)] = (unsigned char)(i + n);
        register int p, q;
        p = 1;
        q = 2;
        s += p + q;
    }
    {
        int k;
        for (k = 0; k < 10; k++)
            s += buf[k];
    }
    return s;
}
int main(void)
{
    return f(1);
}
