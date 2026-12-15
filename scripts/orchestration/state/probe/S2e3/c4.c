extern int g[4];
int main(void)
{
    int r = 0;
    {
        int m[2][3];
        int (*pr)[3] = m;
        r += pr[0][0];
    }
    return r;
}
