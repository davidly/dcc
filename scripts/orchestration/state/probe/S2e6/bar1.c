struct P { int x; int y; };
int sink;
int f(int n)
{
    int r = 0;
    {
        struct T { int a; } t;
        struct P p;
        t.a = n; p.x = 1; p.y = 2;
        r += t.a + p.x;
    }
    {
        struct P q;
        q.x = 3;
        r += q.x;
    }
    return r;
}
int main(void) { return f(1); }
