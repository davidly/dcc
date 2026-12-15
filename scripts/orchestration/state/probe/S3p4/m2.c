static inline int twice(int x)
{
    return x + x;
}
int main(void)
{
    int i = 1;
    int r = 0;
    r += twice(i++);
    return r + i;
}
