typedef unsigned char byte;
#define BLK(n) { byte n = 1; typedef int I; I n##2 = n; r += n + n##2; }
int tb(int v)
{
    int r = v;
    BLK(a)
    BLK(b)
    {
        typedef struct { int u; } S;
        S s;
        enum { E1 = 3, E2 = E1 + 1 };
        s.u = E2;
        r += s.u;
        BLK(c)
    }
    return r;
}
int main(void) { return tb(1); }
