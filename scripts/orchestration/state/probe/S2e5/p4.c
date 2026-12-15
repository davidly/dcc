int g1(void)
{
    const int k = 3;
    k = 4;
    return k;
}

int g2(void)
{
    volatile int v = 3;
    {
        const int c = 1;
        c++;
    }
    return v;
}
