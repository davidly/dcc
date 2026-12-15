int run(int n)
{
    int r;
    {
        enum { v = 3 };
        r = n + v;
    }
    return r;
}
int main(void)
{
    return run(2);
}
