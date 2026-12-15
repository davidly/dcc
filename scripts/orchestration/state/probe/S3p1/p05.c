int inc(int x) { return x + 1; }
int dec(int x) { return x - 1; }
int fp(int sel, int v)
{
    int (*f)(int) = inc;
    int (*tab[2])(int);
    int (*pa)[4];
    int arr[3][4];
    int (*rp)[4] = arr;
    int *(*pf)(void);
    char *names[2];
    tab[0] = inc;
    tab[1] = dec;
    pa = rp;
    (void)pf;
    (void)names;
    {
        int (*f)(int) = dec;
        v = f(v);
    }
    return tab[sel](f(v)) + (*pa)[1] + rp[1][2];
}
int main(void) { return fp(1, 2); }
