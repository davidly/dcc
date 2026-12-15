int vs[2];
int f(unsigned i)
{
    int r = 0;
    { int *p = &vs[i]; int x = *p; r += x; }
    return r;
}
