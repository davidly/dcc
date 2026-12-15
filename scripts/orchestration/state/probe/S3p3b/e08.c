/* undefined goto label */
int f(int a)
{
    int b = a;
    if (b)
        goto nowhere;
    return b;
}

int main(void)
{
    return f(2);
}
