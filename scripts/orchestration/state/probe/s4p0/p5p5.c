/* P5: struct-valued initializer elements of an automatic struct array:
 * the trial parse that builds the element and rewinds when it is not a
 * struct of the element's own type. */
struct m { int a; int b; };

void f(void)
{
    struct m v;
    struct m a[2] = { v, { 7, 8 } };
    v.a = a[0].a;
    v.b = a[1].b;
}
