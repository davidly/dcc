/* Guard probe: block volatile/const/float declarations hiding a function-scope static, a parameter,
   and an outer local that the build still sees. */
int sink;

int u1(int p)
{
    static int s = 4;
    {
        volatile int s = 1;
        s += p;
        sink = s;
    }
    {
        const int s = 2;
        sink += s;
    }
    {
        float s = 2.0f;
        sink += (int)s;
    }
    return s;
}

int u2(int p)
{
    {
        volatile int p = 3;
        p++;
        sink = p;
    }
    for (volatile int p = 0; p < 2; ++p)
        sink += p;
    return p;
}

int u3(void)
{
    static float q = 1.0f;
    static const int cq = 9;
    {
        float q = 3.0f;
        q *= 2;
        sink = (int)q;
    }
    {
        const int cq = 5;
        sink += cq;
    }
    return (int)q + cq;
}
