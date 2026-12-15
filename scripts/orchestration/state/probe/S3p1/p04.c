int gv = 3;
int st(void)
{
    static int a = 1;
    static char buf[4];
    static int arr[2] = { 5, 6 };
    int r = a++;
    {
        static int a = 10;
        static int b = sizeof(b);
        r += a + b;
        a++;
    }
    {
        static int gv = 7;
        r += gv;
    }
    buf[0] = (char)r;
    return r + arr[1] + gv;
}
int st2(void)
{
    static int a = 2;
    return a + st();
}
int main(void) { return st2() + st(); }
