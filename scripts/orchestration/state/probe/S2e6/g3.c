struct P { int x; int y; };
int h1(struct P s) { int r = 0; for (struct P s = {1,2}; s.x < 3; s.x++) r += s.y; return r + s.x; }
int h5(int a) { struct P q; q.x = 1; { struct P q; q.y = 2; { struct P q; q.x = 3; a += q.x; } a += q.y; } return a + q.x; }
int h6(int a) { { volatile struct P q; q.y = 2; { struct P q; q.x = 3; a += q.x; } a += q.y; } return a; }
int h7(int a) { { struct P q; q.y = 2; { volatile struct P q; q.x = 3; a += q.x; } a += q.y; } return a; }
int h8(int a) { for (volatile struct P q = {1,2}; a < 3; a++) a += q.x; return a; }
