struct S { int x; int y; };
int f(int x) { { struct S s; s.x = x; return s.x; } }
int g(int y) { int x = 3; { struct S s; s.y = x; s.x = y; return s.y + s.x; } }
