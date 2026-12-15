/* does the declared type of a LATER local change the old decision? (scratch AST types it int) */
int sink;

int t1(void)
{
    int a[4];
    unsigned char c;

    c = 9;
    a[0] = c >> 1;
    a[1] = c + 100;
    sink = a[0] + a[1];
    return sink;
}

int t2(void)
{
    int a[4];

    {
        unsigned char c;

        c = 9;
        a[0] = c >> 1;
        a[1] = c + 100;
        sink = a[0] + a[1];
    }
    return sink;
}

int t3(void)
{
    int a[4];
    unsigned char c;

    c = 200;
    a[0] = c;
    a[1] = c;
    sink = a[0] + a[1];
    return sink;
}

int t4(void)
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

int t5(void)
{
    int i;
    unsigned char c;

    c = 3;
    for (i = 0; i < c; i++)
        sink += i;
    return sink;
}

int main(void)
{
    return t1() + t2() + t3() + t4() + t5();
}
