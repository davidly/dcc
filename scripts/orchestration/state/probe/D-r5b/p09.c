/* inline callee (byte predicate, boolean leaf, single return, leading local) cloned at call sites */
static inline int isdig(int c)
{
    return c >= '0' && c <= '9';
}
static inline int twice(int a)
{
    int t = a + a;
    return t + 1;
}
static inline int sq(int a)
{
    return a * a;
}
int f(int n)
{
    int s = 0;
    {
        int a = n;
        if (isdig(a))
            s += twice(a);
        s += sq(a + 1);
    }
    {
        int t = 4;
        s += twice(t) + sq(t);
    }
    return s;
}
int main(void)
{
    return f(3);
}
