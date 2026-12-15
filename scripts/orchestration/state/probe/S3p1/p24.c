#define DEF_LOCAL(t, n, v) t n = v
#define USE(n) (n + 1)
int a1(int v)
{
    DEF_LOCAL(int, x, 1);
    {
        DEF_LOCAL(char, x, 2);
        v += USE(x);
    }
    {
        DEF_LOCAL(unsigned, y, 3);
        DEF_LOCAL(long, z, 4L);
        v += (int)(y + z) + USE(x);
    }
    return v;
}
int a2(int v)
{
    DEF_LOCAL(int, x, 1);
    {
        DEF_LOCAL(char, x, 2);
        v += USE(x);
    }
    return v;
}
int main(void) { return a1(1) + a2(2); }
