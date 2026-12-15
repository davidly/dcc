struct S0 { int m0; int m1; int m2[4]; };
int g;
int f1(int x)
{
    {
    struct S0 t2 = { 1, 2, { 3, 4, 5, 6 } };
    t2 = t2;
    if (x) {
        t2.m2[3]--;
    }
    return (x ? t2.m1 : t2.m1);
    }
}
int f2(int x)
{
    {
    struct S0 t2 = { 1, 2, { 3, 4, 5, 6 } };
    return t2.m1 + x;
    }
}
int f3(int x)
{
    {
    struct S0 t2 = { 1, 2, { 3, 4, 5, 6 } };
    t2.m2[3]--;
    return x;
    }
}
int f4(int x)
{
    {
    struct S0 t2 = { 1, 2, { 3, 4, 5, 6 } };
    return (x ? t2.m1 : t2.m1);
    }
}
