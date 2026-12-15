int sink;
int main(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        enum { Q = 3 } e = Q;
        struct S { int a; char b; } v;
        v.a = e + i;
        v.b = 2;
        sink += v.a + v.b;
    }
    {
        enum { A = 1, B } q = B;
        int z = q;
        sink += z;
    }
    return sink;
}
