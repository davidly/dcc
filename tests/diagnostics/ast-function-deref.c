/* `*f` of a function pointer is a function: it cannot be assigned or
 * subscripted. */
typedef int Fn(int);

static int inc(int x)
{
    return x + 1;
}

int main(void)
{
    Fn *f = inc;
    int i = 0;

    *f = inc;
    i = (*f)[1];
    return i;
}
