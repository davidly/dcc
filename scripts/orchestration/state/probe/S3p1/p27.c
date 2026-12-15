int sa(int v)
{
    struct { int a; int b; } x;
    union { int i; char c; } u;
    x.a = v; x.b = v + 1; u.i = x.a;
    {
        struct { int a; int b; } x2;
        struct { char p; } y;
        x2.a = x.b; y.p = (char)x2.a;
        v += x2.a + y.p;
    }
    return v + u.c;
}
int sb(int v)
{
    struct { int a; int b; } x;
    x.a = v;
    return x.a;
}
int main(void) { return sa(1) + sb(2); }
