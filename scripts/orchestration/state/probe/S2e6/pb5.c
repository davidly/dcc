struct P { int x; int y; };
int g1 = 4;
int fn0(int p)
{
    int r = 0;
    {
        static int b = 0;
        r += b;
    }
    {
        typedef struct P BT0;
        BT0 g1;
        g1.x = 1;
        r += g1.x;
    }
    {
        static int gs2 = 6;
        r += gs2;
    }
    return r;
}
int main(void) { return fn0(1); }
