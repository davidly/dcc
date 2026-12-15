#define CAT(a, b) a##b
#define DECL(n) int CAT(v, n) = n
#define BLOCK { int t = 1; t++; r += t; }
#define VAR(n) CAT(v, n)
int mc(void)
{
    int r = 0;
    DECL(1);
    DECL(2);
    BLOCK
    BLOCK
    { DECL(3); r += VAR(3) + VAR(1); }
    r += v2;
    return r;
}
int main(void) { return mc(); }
