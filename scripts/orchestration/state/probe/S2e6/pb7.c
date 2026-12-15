struct P { int x; int y; };
int f(void)
{
    {
        static struct P q;
    }
    static int z = 6;
    return z;
}
int main(void) { return f(); }
