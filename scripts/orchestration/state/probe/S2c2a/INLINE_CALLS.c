int printf(const char *, ...);
static int inl(int a) { int t[4]; int i; for (i = 0; i < 4; i++) t[i] = a + i; return t[3]; }
int main(void)
{
    { int x = inl(1); int y = inl(2); printf("%d\n", x + y); }
    { int z = 0, w[2]; for (int q = 0; q < 2; q++) { w[q] = q; z += w[q]; } printf("%d\n", z); }
    return 0;
}
