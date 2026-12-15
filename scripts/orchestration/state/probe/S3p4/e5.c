int v = 40;
static inline int getv(int w)
{
    return w + v;
}
int run(int n)
{
    int r;
    {
        enum { v = 3 };
        r = v;
    }
    return r + getv(n);
}
int main(void)
{
    return run(2);
}
