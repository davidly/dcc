int kr(a, b, p, fn)
int a;
char b;
int *p;
int (*fn)(int);
{
    {
        int a = 2;
        b += (char)a;
    }
    for (int b = 0; b < 2; b++)
        a += b;
    return a + b + *p + fn(a);
}
int kr2(x)
int x;
{
    int y = x;
    {
        int x = y + 1;
        y = x;
    }
    return x + y;
}
int one(int v) { return v; }
int main(void) { int z = 4; return kr(1, 2, &z, one) + kr2(3); }
