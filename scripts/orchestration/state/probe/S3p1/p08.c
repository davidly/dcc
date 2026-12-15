struct S { int a; };
int tg(void)
{
    int r = 0;
    struct S s0;
    s0.a = 1;
    {
        struct S { int a, b; } s1;
        union U { int i; char c; } u;
        enum E { X, Y = 5 } e = Y;
        struct { int p; int q; } anon;
        s1.a = 2; s1.b = 3; u.i = 4; anon.p = 5; anon.q = (int)e;
        r += s1.a + s1.b + u.c + anon.p + anon.q;
    }
    {
        struct { int p; int q; } anon2;
        anon2.p = 1; anon2.q = 2;
        r += anon2.p + anon2.q;
    }
    return r + s0.a;
}
int main(void) { return tg(); }
