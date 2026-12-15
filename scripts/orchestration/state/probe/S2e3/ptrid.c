#include <stdio.h>

struct pt { int x; int y; };
union uu { int i; char c; };
int sink(int *p) { return *p; }
int pr(int v) { printf("%d\n", v); return v; }
int g = 7;
int ga[4] = {1, 2, 3, 4};

static int hide(int *q, int s)
{
    int r = 0;
    int a[3];
    a[0] = 1; a[1] = 2; a[2] = 3;
    struct pt st;
    st.x = 5; st.y = 6;
    { int *s2 = &r; *s2 += s; }
    { int *a2 = ga; r += a2[1]; a2++; r += *a2; }
    { int *q2 = &g; r += *q2; q2 = q; r += *q2; }
    { struct pt *st2 = &st; r += st2->x + st2->y; st2->x = 9; }
    { int *q = ga; r += q[2]; q++; r += *q; }
    { int *s = &r; *s += 1; }
    { int *a = ga + 3; r += *a; }
    r += a[0] + a[2];
    { int **pp = &q; r += **pp; }
    { struct pt *sp = &st; struct pt **spp = &sp; r += (*spp)->y; }
    { union uu u; union uu *up = &u; up->i = 3; r += up->i; }
    return r + st.x + s;
}

static int lists(int n)
{
    int r = 0, buf[4], i;
    for (i = 0; i < 4; i++) buf[i] = i + n;
    { int *p = buf, *q = buf + 2, k = 1; r += *p + *q + k; p++; q--; r += *p + *q; }
    { int *p = buf, v = 3; *p++ = v; *p++ = v + 1; r += buf[0] + buf[1] + (int)(p - buf); }
    for (int *p = buf; p < buf + 4; p++) r += *p;
    for (int *p = buf, *e = buf + 4; p != e; ++p) { *p += 1; }
    for (int *p = buf; p < buf + 4 && *p < 100; p += 2) r += p[1];
    return r;
}

static int calls(int *base, int n)
{
    int r = 0;
    { int *p = base; r += sink(p); r += sink(p + 1); }
    { int *p = &n; r += sizeof(*p) == sizeof(int); return r + sink(p); }
}

static int flow(int *v, int n)
{
    int r = 0;
    switch (n) {
    case 1: { int *p = v; r += *p; } break;
    case 2: { int *p = v + 1; r += *p; p++; r += *p; } /* fall through */
    default: { int *p = v + 2; r += *p; }
    }
    { int *p = v; if (n > 5) goto out; r += *p; }
    { int *p = v + 3; r += *p; }
out:
    { int *p = v; r += *p; }
    return r;
}

static int sibling(int *v)
{
    int r = 0;
    { int *p = v; { int p2 = 5; int *p3 = &p2; r += *p3; } r += *p; }
    { int *p = v + 1; { int p = 8; r += p; } r += *p; }
    { int p = 4; { int *p = v + 2; r += *p; } r += p; }
    { int *p = v; { int *p = v + 3; r += *p; { int *p = v + 1; r += *p; } } r += *p; }
    return r;
}

static int params(int *v, int k)
{
    int r = 0;
    { int *v = &k; r += *v; }
    { int v = 3; r += v; { int *v = &k; r += *v; } }
    { int *k = v; r += *k; }
    { struct pt *v = 0; r += v == 0; }
    return r + *v + k;
}

static int tail(int n)
{
    typedef struct pt PT;
    int r = 0;
    { PT s; PT *p = &s; p->x = n; p->y = n + 1; r += p->x + p->y; }
    { struct qq { int a; } q; struct qq *p = &q; p->a = 2; r += p->a; }
    { int *p = &n; typedef int I; I *p2 = p; r += *p2; }
    return r;
}

int main(void)
{
    int arr[4];
    arr[0] = 10; arr[1] = 20; arr[2] = 30; arr[3] = 40;
    pr(hide(arr, 2));
    pr(lists(1));
    pr(calls(arr, 3));
    pr(flow(arr, 1)); pr(flow(arr, 2)); pr(flow(arr, 9));
    pr(sibling(arr));
    pr(params(arr, 4));
    pr(tail(3));
    return 0;
}
