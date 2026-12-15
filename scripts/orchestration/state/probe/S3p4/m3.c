int calls;
int tick(void)
{
    return ++calls;
}
static inline int twice(int x)
{
    return x + x;
}
int main(void)
{
    int r = 0;
    r += twice(tick());
    return r;
}
