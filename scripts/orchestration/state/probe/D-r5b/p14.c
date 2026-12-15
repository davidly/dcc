/* macro expands to a whole block with the same declarator spelling many times */
#define STEP { int t = n; s += t; n++; }
int f(int n)
{
    int s = 0;
    STEP
    STEP
    {
        int t = 9;
        STEP
        s += t;
    }
    STEP
    return s;
}
int main(void)
{
    return f(3);
}
