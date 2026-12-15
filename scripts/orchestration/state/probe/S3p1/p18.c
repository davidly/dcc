struct P { int x; int y; };
static inline int add1(int a) { return a + 1; }
static inline int addk(int a) { int k = 2; return a + k; }
int cl(int v)
{
    struct P p = { 1, 2 };
    int arr[3] = { 1, 2, 3 };
    int a = add1(v);
    {
        int k = 5;
        a += addk(k);
    }
    {
        int *q = (int[]){ 4, 5 };
        a += q[1] + p.x + arr[2];
    }
    return a;
}
int main(void) { return cl(1); }
