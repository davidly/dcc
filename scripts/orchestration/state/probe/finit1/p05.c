struct C { char name[2][4]; int n; };
int main(void){ struct C c1 = { .name[1] = "ab", .n = 3 }; return c1.n; }
