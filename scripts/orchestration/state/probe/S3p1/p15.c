int g2(int v)
{
    int r = v;
    {
        int grid[2][3];
        int (*rp)[3] = grid;
        int (*(*pp))[3];
        int i;
        for (i = 0; i < 3; i++) rp[1][i] = i;
        pp = &rp;
        r += (*pp)[1][2];
    }
    return r;
}
int main(void) { return g2(1); }
