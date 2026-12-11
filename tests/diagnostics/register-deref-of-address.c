/* `*&x` is x, but a register object still may not have its address taken:
 * the fold of `*&x` leaves register objects alone so `&x` is diagnosed. */
int f(void)
{
    register int v = 3;

    return *&v;
}

int g(void)
{
    register int w = 4;
    int *p = &*&w;

    return *p;
}
