/* __func__, __LINE__, __COUNTER__ in function with nested declarations */
int line1, line2;
int f(int n)
{
    const char *nm = __func__;
    {
        int d = __LINE__;
        line1 = d;
    }
    {
        int d = __LINE__;
        line2 = d + nm[0];
    }
    return n;
}
int main(void)
{
    return f(3) + line1;
}
