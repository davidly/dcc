/* later same-name local / global of same spelling: conflation shapes */
int g[300];
int k;
unsigned char ub;
int gw;

int f1(void)
{
    int t = 0;
    int i;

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
    int t = 0;
    int i;

    for (i = 0; i < 10; i++)
        t += ub + i;
    {
        unsigned char ub = 3;
        t += ub;
    }
    return t;
}

/* i < gw reads a global int; a later local gw of byte type: old reads the global (declines), new sees the later local */
int f3(void)
{
    int t = 0;
    int i;

    for (i = 0; i < gw; i++)
        t += i;
    {
        unsigned char gw = 3;
        t += gw;
    }
    return t;
}

/* outer local lim (initialised) shadowed by a later inner byte local lim */
int f4(void)
{
    int t = 0;
    int lim = 300;
    int i;

    for (i = 0; i < lim; i++)
        t += i;
    {
        unsigned char lim = 3;
        t += lim;
    }
    return t;
}

/* i < lim: outer lim has no init, inner later lim has init */
int f5(void)
{
    int t = 0;
    int lim;
    int i;

    lim = 10;
    for (i = 0; i < lim; i++)
        t += i;
    {
        int lim = 300;
        t += lim;
    }
    return t;
}

/* the target is read inside an inner block where a nested same-named variable is declared later in the same block */
int f6(void)
{
    int t = 0;
    int a[8];
    int j;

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
    return f1() + f2() + f3() + f4() + f5() + f6();
}
