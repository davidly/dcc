int g[8];
int f1(int n)
{
    int x = 1, s = 0, i;
    int *p = g;
    for (i = 0; i < n; i++) s += x + *p;
    {
        int x = 5;
        int *p = g + 1;
        i = 0;
        while (i < n) { s += x + *p; x++; i++; }
    }
    return s;
}
int main(void) { return f1(3); }
