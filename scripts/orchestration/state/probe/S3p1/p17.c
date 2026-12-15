int lb(int v)
{
    int r = 0;
loop:
    {
        int t = r + 1;
        r = t;
    }
    if (r < v)
        goto loop;
    {
        int loop = 2;
        r += loop;
    }
    for (int i = 0, s = 1; i < 2; i++) {
        enum { A = 2, B = A + 1 };
        r += s + A + B;
    }
    for (enum { C = 4 } e = C; e < 6; e++)
        r += e;
    return r;
}
int main(void) { return lb(3); }
