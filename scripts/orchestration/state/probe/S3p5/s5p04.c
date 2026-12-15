int g[300];

int f1(void)
{
    int i, t = 0;

    for (i = 0; i < 10; i++)
        t += g[i];
    return t;
}

int f2(void)
{
    int i, t = 0;

    for (i = 0; i < 10; i++)
        t += g[i];
    {
        int q = 1000;
        t += q;
    }
    return t;
}

int f3(void)
{
    int i, t = 0;

    for (i = 0; i < 10; i++)
        t += g[i];
    {
        int q;
        t += q;
    }
    return t;
}

int main(void)
{
    return f1() + f2() + f3();
}
