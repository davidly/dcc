int printf(const char *, ...);
int main(int argc, char **argv)
{
    int n = argc + 3;
    {
        int a[] = {1, 2, 3};
        const int k = 5;
        register int i, j;
        static int s = 7;
        static char buf[] = "hi";
        int *p, q[2][3];
        for (i = 0; i < 3; i++) { int a = i; j = a + k; s += j; }
        printf("%d %d %d\n", a[1], s, (int)sizeof q + buf[0] + n);
        switch (n) { case 4: { int e = 1; s += e; } default: ; }
    }
    return 0;
}
