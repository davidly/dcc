/* callee local/param names collide with caller locals and a global */
int a;
static inline int addg(int x)
{
    return x + a;
}
static inline int shad(int x)
{
    int a2 = x * 2;
    return a2 + a;
}
int f(int n)
{
    int a = 10;
    int r = 0;
    {
        int x = 3;
        r += addg(x) + shad(a);
    }
    return r + n;
}
int main(void)
{
    a = 5;
    return f(1);
}
