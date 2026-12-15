int g;
static int sq(int a) { int t = a * a; return t; }
static int sq2(int a) { { int t = a; return t * 2; } }
int m1(int v)
{
    int t = 3;
    {
        int a = sq(t);
        int r = sq2(a);
        t += r;
    }
    return t + v + g;
}
int m2(int v)
{
    int a = v, t = 5;
    {
        int t = sq(a);
        a += sq2(t);
    }
    return a + t;
}
int main(void) { return m1(1) + m2(2); }
