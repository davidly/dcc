int f(void) { int n; int m; { int (*pa)[4]; (void)pa; } n = 3; m = n; return m; }
int main(void) { return f(); }
