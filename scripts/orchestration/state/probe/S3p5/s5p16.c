/* renamed (#b) counters: declared in a nested block */
int sink;

int n1(int c)
{
    if (c) {
        int i;

        for (i = 0; i < 10; i++)
            sink += i;
    }
    return sink;
}

int n2(int c)
{
    int i;

    if (c) {
        for (i = 0; i < 10; i++)
            sink += i;
    }
    return sink;
}

int n3(int c)
{
    int i;

    for (i = 0; i < 10; i++)
        sink += i;
    {
        int i;

        for (i = 0; i < 10; i++)
            sink += i;
    }
    return sink + c;
}

int main(void)
{
    return n1(1) + n2(1) + n3(1);
}
