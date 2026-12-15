/* ## paste makes the declarator and its uses */
#define CAT(a, b) a##b
#define MK(i) CAT(var, i)
int f(int n)
{
    int s = 0;
    {
        int MK(1) = n;
        int MK(2) = 4;
        s += MK(1) * MK(2);
    }
    {
        int MK(1) = 9;
        s += MK(1);
    }
    return s;
}
int main(void)
{
    return f(2);
}
