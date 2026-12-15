struct V { unsigned long value; int count; unsigned long left, right, arith; };
struct V vs[2];
int cnt;
int f(unsigned i)
{
    unsigned long x;
    { const struct V *p = &vs[i];
      x = p->value;
      cnt = p->count;
      if ((x << cnt) != p->left || (x >> cnt) != p->right ||
          (unsigned long)((long)x >> cnt) != p->arith) return 1; }
    return 0;
}
