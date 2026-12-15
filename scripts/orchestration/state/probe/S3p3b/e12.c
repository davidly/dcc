/* errors inside a static inline body and a function with local struct, typedef and string */
static inline int in1(int x)
{
    return x + not_declared;
}

int f(int a)
{
    typedef struct { int p; } T;
    T t;
    const char *s = "text";
    t.p = a;
    t.q = 1;
    return in1(t.p) + s[0];
}

int main(void)
{
    return f(2);
}
