int g;
int main(int argc, char **argv)
{
    int n = argc + 3;
    {
        int n = 2, k;
        for (k = 0; k < 3; k++) { int n = k; g += n; }
        g += n;
    }
    { int q = 1; g += q; }
    switch (n) { case 4: { int e = 1; g += e; } default: ; }
    return g;
}
