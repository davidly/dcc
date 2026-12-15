/* bounds / dependency kinds */
unsigned char ub;
int gi;

int lim7(void);

int h1(unsigned char n)
{
    int t = 0;
    int i;

    for (i = 0; i < n; i++)
        t += i;
    return t;
}

int h2(int n)
{
    int t = 0;
    int i;

    for (i = 0; i < n; i++)
        t += i;
    return t;
}

int h3(void)
{
    int t = 0;
    int i;

    for (i = 0; i < ub; i++)
        t += i;
    return t;
}

int h4(void)
{
    int t = 0;
    int i;

    for (i = 0; i < gi; i++)
        t += i;
    return t;
}

int h5(void)
{
    int t = 0;
    int lim = 300;
    int i;

    for (i = 0; i < lim; i++)
        t += i;
    return t;
}

int h6(void)
{
    int t = 0;
    static int lim = 10;
    int i;

    for (i = 0; i < lim; i++)
        t += i;
    return t;
}

int h7(void)
{
    int t = 0;
    int i;

    for (i = 0; i < lim7(); i++)
        t += i;
    return t;
}

int h8(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 20; i++) {
        int lim8;
        lim8 = 700;
        t += i + lim8;
    }
    return t;
}

int h9(void)
{
    int t = 0;
    int n9;
    int i;

    for (i = 0; i < n9; i++)
        t += i;
    n9 = 400;
    return t;
}

/* use before a later same-name local initialised in an inner block */
int h10(void)
{
    int t = 0;
    int i;
    int lim;

    lim = 10;
    for (i = 0; i < lim; i++)
        t += i;
    return t;
}

int lim7(void)
{
    return 5;
}

int main(void)
{
    return h1(3) + h2(4) + h3() + h4() + h5() + h6() + h7() + h8() + h9() + h10();
}
