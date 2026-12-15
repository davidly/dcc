struct V { unsigned long value; int count; };
struct V vs[2];
int f(unsigned i)
{
    int r = 0;
    { struct V *p = &vs[i]; int x; x = p->count; r += x; }
    return r;
}
