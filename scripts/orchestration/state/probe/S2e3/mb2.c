struct V { unsigned long value; int count; };
struct V vs[2];
int cnt;
int f(unsigned i)
{
    unsigned k;
    for (k = 0; k < 2; ++k) {
        const struct V *p = &vs[i];
        unsigned long x = p->value;
        cnt = p->count;
        if (x != 0) return 1;
    }
    return 0;
}
