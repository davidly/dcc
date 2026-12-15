struct C { char name[2][4]; int n; };
int main(void){ struct C c1 = { {"ab","cd"}, 3 }; struct C c2 = { .name = {"ab", [1]="x"}, .n = 3 }; return c1.n+c2.n; }
