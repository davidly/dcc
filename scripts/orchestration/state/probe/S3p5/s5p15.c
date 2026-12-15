/* same bodies, byte local declared BEFORE vs AFTER the narrowing target */
int sink;

int u1(void)
{
    unsigned char c;
    int a[4];
    int i;

    c = 3;
    for (i = 0; i < c; i++)
        a[i] = i;
    sink = a[0];
    return sink;
}

int u2(void)
{
    int a[4];
    int i;
    unsigned char c;

    c = 3;
    for (i = 0; i < c; i++)
        a[i] = i;
    sink = a[0];
    return sink;
}

int u3(void)
{
    unsigned char c;
    int a[4];

    c = 9;
    a[0] = c >> 1;
    a[1] = c & 7;
    sink = a[0] + a[1];
    return sink;
}

int u4(void)
{
    int a[4];
    unsigned char c;

    c = 9;
    a[0] = c >> 1;
    a[1] = c & 7;
    sink = a[0] + a[1];
    return sink;
}

int main(void)
{
    return u1() + u2() + u3() + u4();
}
