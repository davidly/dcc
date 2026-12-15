/* declaration spelled by a macro whose name also appears as an ordinary global */
int shadow;
#define shadow shadow2
int f(int n)
{
    int s = 0;
    {
        int shadow = n;
        s += shadow;
    }
    return s;
}
#undef shadow
int h(int n)
{
    {
        int shadow = n;
        return shadow;
    }
}
int main(void)
{
    return f(3) + h(1);
}
