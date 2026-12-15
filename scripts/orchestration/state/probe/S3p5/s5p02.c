/* bounds read from a variable: the dependency is a parameter, a global, a later local, a static local */
unsigned char ub;
int gi;

int h1(unsigned char n)
{
    int i, t = 0;

    for (i = 0; i < n; i++)
        t += i;
    return t;
}

int h2(int n)
{
    int i, t = 0;

    for (i = 0; i < n; i++)
        t += i;
    return t;
}

int h3(void)
{
    int i, t = 0;

    for (i = 0; i < ub; i++)
        t += i;
    return t;
}

int h4(void)
{
    int i, t = 0;

    for (i = 0; i < gi; i++)
        t += i;
    return t;
}

int h5(void)
{
    int i, t = 0;
    int lim = 300;

    for (i = 0; i < lim; i++)
        t += i;
    return t;
}

int h6(void)
{
    int i, t = 0;
    static int lim = 10;

    for (i = 0; i < lim; i++)
        t += i;
    return t;
}

int h7(void)
{
    int i, t = 0;

    for (i = 0; i < lim7(); i++)
        t += i;
    return t;
}

int h8(void)
{
    int i, t = 0;

    for (i = 0; i < 20; i++) {
        int lim8 = 700;
        t += i + lim8;
    }
    return t;
}

int h9(void)
{
    int i, t = 0, n9;

    for (i = 0; i < n9; i++)
        t += i;
    n9 = 400;
    return t;
}

int lim7(void)
{
    return 5;
}

int main(void)
{
    return h1(3) + h2(4) + h3() + h4() + h5() + h6() + h7() + h8() + h9();
}
