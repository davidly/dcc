/* two errors in one body */
int f(int a)
{
    int b = a;
    b = nope1(b);
    if (b)
        b = nope2;
    return b;
}

int main(void)
{
    return f(2);
}
