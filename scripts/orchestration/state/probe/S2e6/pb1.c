struct P { int x; int y; };
int sink;
int f(void)
{
    struct P b;
    b.x = 1;
    {
        static int b = 0;
        sink += b;
    }
    return b.x;
}
int main(void) { return f(); }
