extern int g[4];
int main(void)
{
    int r = 0;
    {
        int *pv = g;
        const int *cp = g;
        r += *pv + *cp;
    }
    return r;
}
