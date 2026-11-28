#define mn(a, b) ((a) < (b) ? (a) : (b))
int f(int m, int n)
{
    int r = mn(m,

               n);
    int s = mn(m
               + 1, n);
    return r + s
}
