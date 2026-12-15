/* #define/#undef inside a function body changes the spelling used later */
int f(int n)
{
    int s = 0;
#define W first
    {
        int W = n;
        s += W;
    }
#undef W
#define W second
    {
        int W = n + 1;
        s += W;
    }
#undef W
    return s;
}
int main(void)
{
    return f(3);
}
