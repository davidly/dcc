#define ENABLE 1
int cf(int v)
{
    int r = v;
#if ENABLE
    int a = 1;
    {
        int b = 2;
        r += a + b;
    }
#else
    int a = 10;
    {
        int b = 20;
        r += a + b + undeclared_name;
    }
#endif
#if 0
    int dead_decl = 7;
    {
        int dead_inner = 8;
    }
#elif ENABLE
    int live = 3;
    r += live;
#endif
#if defined(ENABLE) && !defined(NOPE)
    for (int i = 0; i < 2; i++) { int t = i; r += t; }
#endif
    return r;
}
int main(void) { return cf(1); }
