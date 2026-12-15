/* later same-name local after the loop; global of the same spelling read inside the narrowed range */
int g[300];
int k;
unsigned char ub;

int f1(void)
{
    int i, t = 0;

    for (i = 0; i < 10; i++)
        t += g[i] + k;
    {
        int k = 1000;
        t += k;
    }
    return t;
}

int f2(void)
{
    int i, t = 0;

    for (i = 0; i < 10; i++)
        t += ub + i;
    {
        unsigned char ub = 3;
        t += ub;
    }
    return t;
}

int f3(void)
{
    int a[8];
    int j, t = 0;

    for (j = 0; j < 8; j++)
        a[j] = j;
    for (j = 0; j < 8; j++)
        t += a[j];
    {
        int j = 500;
        t += j;
    }
    return t;
}

int main(void)
{
    return f1() + f2() + f3();
}
