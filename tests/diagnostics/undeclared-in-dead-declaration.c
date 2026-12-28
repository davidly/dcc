/* An undeclared name in a declaration is reported even where nothing runs it. */
int f(int x)
{
    return x;
    {
        int y = first;
    }
}

int main(void)
{
    {
        goto out;
        {
            int z = second;
        }
    }
out:
    return f(1);
}
