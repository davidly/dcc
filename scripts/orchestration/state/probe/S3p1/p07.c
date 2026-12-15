typedef int T;
typedef T U[3];
int ty(void)
{
    T a = 1;
    {
        typedef char T;
        T b = 2;
        a += b;
        {
            int T = 4;
            a += T;
        }
    }
    {
        typedef long L;
        typedef struct { int x; int y; } P;
        L l = 5;
        P p;
        p.x = 1;
        p.y = (int)l;
        a += p.x + p.y;
    }
    {
        U u;
        u[0] = a;
        a += u[0];
    }
    return a;
}
int main(void) { return ty(); }
