struct m { int a; int b; };

void f(void)
{
    struct m a[2] = { undefined_el, { 7, 8 } };
    a[0].a = 1;
}
