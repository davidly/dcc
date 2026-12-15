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
    { struct P p; int *k = &r; p.x = 1; *k += p.x; }
return r;
}
