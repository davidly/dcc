void f(void)
{
    {
        int n;
        char buf[n];
        n = 1;
        buf[0] = 0;
    }
}

void g(void)
{
    for (int m = 1; m < 4; m++) {
        char buf[m];
        buf[0] = 1;
    }
}

void h(int p)
{
    {
        int k;
        int arr[sizeof k + 1];
        k = 2;
        arr[0] = p;
    }
}
