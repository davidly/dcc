/* Row 14: const/volatile assignment diagnostics in nested blocks */
int k = 7;

int g1(void)
{
    {
        const int k = 3;
        k = 4;
        k++;
        return k;
    }
}

int g2(void)
{
    const int c = 5;
    {
        const int c = 6;
        {
            c += 2;
        }
    }
    for (const int j = 0; j < 3; ++j)
        k += j;
    return c;
}

int g3(void)
{
    {
        const float f = 2.0f;
        f = 3.0f;
    }
    return 0;
}

int g4(void)
{
    {
        const int a[2] = {1, 2};
        a[0] = 3;
    }
    {
        const int z = 1;
        int *p = &z;
        *p = 2;
    }
    return 0;
}
