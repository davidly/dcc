int add(int a, int b) { return a + b; }
int f(void)
{
    register int n;
    int *q;
    int r;
    { int (*pa)[4]; int (*fp)(int, int) = add; (void)pa; (void)fp; }
    { int (*fa[2])(int, int); (void)fa; }
    n = 3;
    q = &r;
    *q = n;
    return r;
}
int main(void) { return f(); }
