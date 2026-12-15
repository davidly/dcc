int gf(int);
int gx = 3;
int ex(void)
{
    int r = 0;
    extern int gx;
    int gf(int);
    {
        int gx = 4;
        r += gx;
        {
            extern int gx;
            r += gx;
        }
    }
    {
        int gf = 5;
        r += gf;
    }
    r += gf(r);
    return r + gx;
}
int gf(int a) { return a * 2; }
int main(void) { return ex(); }
