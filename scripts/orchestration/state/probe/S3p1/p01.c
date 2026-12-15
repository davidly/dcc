enum { K = 10 };
int r09(void) { { enum { K = K + 1 }; return K; } }
int r10(void) { int a = 1; { enum { K = 7 }; a += K; } return a + K; }
int main(void) { return r09() + r10(); }
