struct S { int a; };

int f(int n)
{
    struct S a = { 1 }, b = { 2 }, w = { 3 };
    (n ? a : b) = w;
    return a.a;
}
