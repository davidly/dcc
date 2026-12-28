struct m { int a; int b; };

void f(void)
{
    struct m a[] = { 1, 2, 3, 4 };
    a[0].a = 1;
}
