struct S { int a; int b; };
struct S gs;
int f1(struct S s) { { struct S s; s.a = 1; return s.b; } }
int f2(int x) { struct S s; s.a = x; { struct S s; s.b = 2; x += s.a; } return x + s.a; }
int f3(int x) { { struct S gs; gs.a = x; return gs.a; } }
int f4(int x) { int i; for (struct S s = {1,2}; x < 3; x++) { x += s.a; } return x; }
int f5(int x) { { struct T { int q; } t; t.q = x; return t.q; } }
int f6(int x) { struct S o; { struct S { int z; } in; in.z = x; return in.z + o.a; } }
int f7(int x) { { struct { int a; struct { int b; } n; } an; an.n.b = x; return an.a + an.n.b; } }
