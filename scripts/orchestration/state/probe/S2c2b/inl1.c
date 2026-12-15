/* static inline bodies with nested-block locals, inlined into other functions */
static inline int pick(int a, int b)
{
    int r = a;
    if (a < b) { int t = b - a; r = t * 2; { int u = t + 1; r += u; } }
    return r;
}

static inline void bump(int *p, int n)
{
    int i;
    for (i = 0; i < n; i++) { int w = i + 1; *p += w; }
}

int sink(int);

int main(int argc, char **argv)
{
    int s = 0;
    int k;
    { int x = argc; s += pick(x, 5); }
    { int x = argc + 1; s += pick(x, 9); bump(&s, x); }
    for (k = 0; k < 3; k++) { int y = k; s += pick(y, s); }
    return s + sink(argc);
}
