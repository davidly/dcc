/* error inside a function body (undeclared identifier) */
int f(int a)
{
    int b = a + 1;
    return b + undefined_name;
}

int main(void)
{
    return f(1);
}
