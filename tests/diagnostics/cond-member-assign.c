struct S { int a; };

int f(int n)
{
    struct S a = { 1 }, b = { 2 };
    (n ? a : b).a = 5;
    return a.a;
}
