struct S { int a, b, c; };
struct S mk(int x);
int printf(const char *, ...);
int main(void)
{
    {
        int t[10];
        register int i;
        for (i = 0; i < 10; i++) t[i] = i;
        {
            struct S s = mk(t[3]);
            printf("%d\n", s.b + mk(t[4]).c);
        }
    }
    return 0;
}
struct S mk(int x) { struct S r; r.a = x; r.b = x + 1; r.c = x + 2; return r; }
