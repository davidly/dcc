void f(void)
{
    int total;
    total = 0;
    for (int n = 0; n < 4; n++) {
        total += sizeof n;
    }
}

void g(void)
{
    for (int m = 1; m < 4; m++) {
        char buf[sizeof m];
        buf[0] = 1;
    }
}

void h(void)
{
    {
        int n;
        int arr[sizeof n];
        n = 1;
        arr[0] = n;
    }
}
