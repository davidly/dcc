/* error inside a macro-expanded statement */
#define BAD(x) do { (x) = missing_fn(x); } while (0)
#define TWICE(x) { BAD(x); BAD(x); }

int f(int a)
{
    int b = a;
    TWICE(b);
    return b;
}

int main(void)
{
    return f(2);
}
