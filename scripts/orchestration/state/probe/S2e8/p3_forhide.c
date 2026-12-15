/* S2e8 Phase 0 probe: a for-init declaration that defines a tag AND hides an enumerator. */
enum { A = 5, B = 6 };

int f(void)
{
    int r = 0;
    for (struct S { int m; } A = { 1 }; A.m < 3; ++A.m)
        r += A.m;
    return r;
}

int g(int n)
{
    int r = 0;
    for (enum { Q = 1 } B = Q; B < n; ++B)
        r += B;
    return r;
}

int h(int n)
{
    int r = 0;
    for (int B = 0; B < n; ++B)
        r += B;
    return r;
}

int main(void)
{
    return f() + g(3) + h(3);
}
