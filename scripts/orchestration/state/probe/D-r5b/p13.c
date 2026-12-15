/* #if inside a body, macro-controlled declaration present/absent */
#define WANT 1
int f(int n)
{
    int s = 0;
#if WANT
    {
        int r = n;
        s += r;
    }
#else
    {
        int r = n * 2;
        s += r;
    }
#endif
#ifdef NOPE
    {
        int zz = 1;
        s += zz;
    }
#endif
    {
        int r = 3;
        s += r;
    }
    return s;
}
int main(void)
{
    return f(3);
}
