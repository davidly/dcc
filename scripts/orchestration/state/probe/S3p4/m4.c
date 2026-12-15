static inline int twice(int x)
{
    return x + x;
}
static inline int pick(int a, int b)
{
    return a > b ? a : b;
}
int main(void)
{
    int i = 1;
    int j = 10;
    int r = twice(i) + twice(j) * pick(i, j);
    return r;
}
