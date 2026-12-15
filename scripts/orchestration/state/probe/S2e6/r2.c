struct S0 { int m0; int m1; int m2[4]; };
int f1(int x)
{
    {
    struct S0 a = { 1, 2, { 3, 4, 5, 6 } };
    int y = a.m1;
    return y + x;
    }
}
int f2(int x)
{
    {
    struct S0 a = { 1, 2, { 3, 4, 5, 6 } };
    struct S0 b = a;
    return b.m1 + x;
    }
}
int f3(int x)
{
    {
    struct S0 a = { 1, 2, { 3, 4, 5, 6 } };
    int y = sizeof a;
    return y + x;
    }
}
int f4(int x)
{
    {
    struct S0 a = { 1, 2, { 3, 4, 5, 6 } };
    int z[2] = { a.m0, a.m1 };
    return z[1] + x;
    }
}
int f5(int x)
{
    for (struct S0 a = { 1, 2, { 3, 4, 5, 6 } }; x < 3; x++) { x += a.m1; }
    return x;
}
