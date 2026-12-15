/* duplicate goto label, one inside a nested block */
int f(int a)
{
    int b = a;
dup:
    b++;
    {
dup:
        b--;
    }
    if (b > 5)
        goto dup;
    return b;
}

int main(void)
{
    return f(2);
}
