struct m { int a; int b; };

void f(void)
{
    struct m a = undefined_var;
    a.a = 1;
}
