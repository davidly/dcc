enum { a = 1 };

static inline int once(int n)
{
    enum { a = 1, b = 2 };
    return n + a + b;
}

int main(void)
{
    return once(3);
}
