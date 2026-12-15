struct P { int x; int y; };
int f(void)
{
    if (1) {
        {
            static struct P q;
        }
        static int z = 6;
    }
    return 0;
}
int main(void) { return f(); }
