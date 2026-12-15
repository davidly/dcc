struct V { unsigned long value; int count; };
struct V vs[2];
int cnt;
int f(unsigned i)
{
    unsigned k;
    for (k = 0; k < 2; ++k) {
        struct V *p = &vs[i];
        cnt = p->count;
    }
    return 0;
}
