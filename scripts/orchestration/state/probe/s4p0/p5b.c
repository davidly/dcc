struct m { int a; int b; };

void f(void)
{
    struct m a[2] = { 1, 2, 3, 4 };
    int x;
    x = a[0].a + a[1].b;
}
