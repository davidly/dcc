/* S2e8 Phase 0 probe: a block local that shadows an enumerator, then a barrier span, then a use. */
enum { A = 5, B = 6 };

int f(void)
{
    int A = 1;
    int r = 0;
    { enum { Z = 1 }; r += Z; }
    r += A;
    { int B = 2; { enum { Y = 3 }; r += Y; } r += B; }
    return r;
}

int g(void)
{
    int r = 0;
    for (enum { Q = 1 } q = Q; q < 3; ++q) { int A = 4; r += A + q; }
    { enum { A = 9 }; r += A; }
    return r;
}

int main(void)
{
    return f() + g();
}
