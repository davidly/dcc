int calls;
int tick(void)
{
    return ++calls;
}
static inline int pick(int a, int b)
{
    return a > b ? a : b;
}
int main(void)
{
    int r = 0;
    r += pick(tick(), tick());
    return r;
}
