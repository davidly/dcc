struct P { int x; int y; };
union U { int i; char c[2]; };
int sink;
int f(void)
{
    struct P y;
    y.x = 1;
    for (union U y = { 0 }; y.i < 3; y.i++)
        sink += y.i;
    return y.x;
}
int main(void) { return f(); }
