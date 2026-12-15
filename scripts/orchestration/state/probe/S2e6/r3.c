struct S { int a; int b; };
struct V { volatile int a; int b; };
union U { int a; char b; };
int f1(int x) { { volatile struct S vs; vs.a = x; return vs.b; } }
int f2(int x) { { struct V vm; vm.a = x; return vm.b; } }
int f3(int x) { { const volatile struct S cv = { 1, 2 }; return cv.a + x; } }
int f4(int x) { { volatile union U vu; vu.a = x; return vu.b; } }
int f5(int x) { { volatile struct S vs; struct S *p = (struct S *)&vs; return p->a + x; } }
int f6(int x) { { volatile struct S vs; vs.a = x; vs = vs; return vs.a; } }
