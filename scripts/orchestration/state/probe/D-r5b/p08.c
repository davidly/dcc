/* nested macros, arguments containing macros, multi-line invocation */
#define ADD(a, b) ((a) + (b))
#define TWICE(x) ADD(x, x)
#define LOC(v) { int tmp = (v); acc += TWICE(tmp); }
int acc;
int f(int n)
{
    int s = 0;
    LOC(n)
    {
        int tmp = 2;
        LOC(ADD(tmp,
                n))
        s += tmp;
    }
    LOC(s)
    return s + acc;
}
int main(void)
{
    return f(3);
}
