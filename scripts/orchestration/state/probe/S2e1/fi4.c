typedef unsigned char u8;
int g;
int *gp;
static inline int sq(int v)
{
    int t = 0;
    for (int i = 0; i < v; i++)
        t += i;
    return t;
}

int f1(int a)
{
    int t = 0;
    for (enum { A1, B1 = 3 } e = A1; e < B1; e++)
        t += e;
    for (struct S { int x; } s = { 1 }; s.x < 4; s.x++)
        t += s.x;
    for (int i = 0, *p = &t; i < 3; i++)
        *p += i;
    for (int i = 0; i < (int)sizeof(i) + 2; i++)
        t += (int)sizeof i;
    for (int i = 0; i < 3; i++) {
        gp = &i;
        t += *gp;
    }
    for (u8 c = 0; c < 4; c++)
        t += c;
    for (int i = 0, j = 5; i < j; i++, j--)
        t += i * j;
    for (long i = 0, j = 5; i < j; i++, j--)
        t += (int)(i * j);
    return t + sq(a);
}

int f2(int a)
{
    int t = 0;
    int arr[4];
    for (int i = 0; i < 4; i++)
        arr[i] = i * a;
    for (int i = 0; i < 4; i++)
        t += arr[i];
    for (int i = 0; i < 4; i++) {
        int j = i;
        {
            int i = j + 1;
            t += i;
        }
    }
    for (int i = 0; i < 4; i++)
        for (int *i2 = &arr[i]; i2 < &arr[4]; i2++)
            t += *i2;
    for (const int i = 3; t < i; t++)
        ;
    for (volatile int i = 0; i < 3; i++)
        t += i;
    return t;
}

int f3(int a)
{
    int t = 0;
    {
        {
            for (int i = 0; i < 3; i++) {
                int u = i;
                for (int j = 0; j < u; j++) t += j;
            }
        }
        for (int i = 0; i < 3; i++) t += i;
    }
    return t + a;
}

int f4(int n)
{
    int t = 0;
    for (int i = 0; i < n; i++) {
        int vla[n];
        vla[0] = i;
        t += vla[0];
    }
    for (int i = 0; i < n; i++) {
        static int s;
        s += i;
        t += s;
    }
    return t;
}

int main(int argc, char **argv)
{
    return f1(argc) + f2(argc) + f3(argc) + f4(argc);
}
