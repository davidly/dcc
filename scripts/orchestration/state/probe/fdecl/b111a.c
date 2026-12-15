int f(void) { register int n; n = 3; return n; }
int main(void) { return f(); }
