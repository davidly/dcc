struct P { int x; int y; };
struct Q { struct P in; int arr[3]; int *p; };
union U { int i; char c[2]; };
struct B { unsigned a : 3; unsigned b : 5; int c; };
int gsink;
struct P mk(int a) { struct P r; r.x = a; r.y = a + 1; return r; }
int take(struct P p) { return p.x + p.y; }
int main(int argc, char **argv)
{
    int r = 0, x = 1, arr[2];
    int *p = &x;
    struct P outer;
    arr[0] = 1; arr[1] = 2; outer.x = 7; outer.y = 8;
    { struct P x; x.x = argc; x.y = 2; r += x.x + x.y; }
    { struct P p; p = mk(argc); r += p.x; r += take(p); }
    { struct P arr; arr.x = 3; arr.y = 4; r += arr.x + sizeof arr; }
    { struct Q outer; outer.in.x = 1; outer.arr[2] = 5; outer.p = &x; r += outer.in.x + outer.arr[2] + *outer.p; }
    { struct P s, t, *q; s.x = argc; s.y = 1; t = s; q = &s; r += t.x + q->y + (&s)->x + (*&s).y + sizeof s + sizeof(struct P); }
    { union U u; u.i = 0x1234; r += u.c[0] + u.c[1]; }
    { struct B b; b.a = 5; b.b = 17; b.c = 9; r += b.a + b.b + b.c; }
    { struct P a, b; a.x = 1; a.y = 2; b = a; if (argc) b = outer; r += b.x; }
    { struct P s; s.x = 1; s.y = 2; { struct P s; s.x = 3; s.y = 4; r += s.x; } r += s.y; }
    { struct P p; int *k = &r; p.x = 1; *k += p.x; }
    p = &r;
    return r + *p;
}
