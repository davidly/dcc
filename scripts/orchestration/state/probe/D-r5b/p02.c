/* function-like macro expanding to a whole declaration, same spelling in sibling blocks */
#define DECL(t, n, v) t n = v;
int f(int n)
{
    int s = 0;
    if (n) {
        DECL(int, a, n)
        DECL(int, b, a + 1)
        s += a + b;
    } else {
        DECL(int, a, 7)
        DECL(char, b, 2)
        s += a + b;
    }
    return s;
}
int main(void)
{
    return f(3);
}
