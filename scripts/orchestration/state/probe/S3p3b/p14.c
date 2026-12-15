/* function ending at EOF: a valid last function with no trailing newline-free main */
int g;

static int last(int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++) {
        if (i == 3)
            goto done;
        s += i;
    }
done:
    return s;
}

int main(void)
{
    g = last(5);
    return g;
}
