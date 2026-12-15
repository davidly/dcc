static inline int getv(int w)
{
    int *e = &w;
    return *e;
}
int main(void)
{
    int n = 1;
    return getv(n + 1);
}
