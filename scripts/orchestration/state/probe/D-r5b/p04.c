/* stringify must not create identifiers; names inside # are not uses */
#define S(x) #x
#define SHOW(x) (S(x)[0] + (x))
int f(int n)
{
    int abc = n;
    {
        int def = 3;
        return SHOW(abc) + SHOW(def);
    }
}
int main(void)
{
    return f(2);
}
