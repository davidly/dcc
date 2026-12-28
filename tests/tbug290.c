/* BUG-290: an enumerator declared at the top of a function hides a file-scope
 * object of the same name, until an inner block declares the name again. */
#include <stdio.h>

int zz = 3;
int arr[4] = { 7, 8, 9, 10 };
long wide = 70000L;

static int top(void)
{
    enum { zz = 40, arr = 41 };
    int v = zz + 1;
    return v + zz + arr;
}

static int calls(int n)
{
    enum { wide = 5 };
    int sum = 0;
    for (int i = wide; i < n + wide; i++) sum += i * wide;
    if (n) { int k = n; sum += wide + k; }
    return sum + (int)sizeof(wide);
}

/* The same in a block; an initializer names the constant first. */
static int block(int n)
{
    int sum = 0;
    if (n) {
        enum { wide = 5 };
        for (int i = wide; i < n + wide; i++) sum += i * wide;
        { int k = wide; sum += k + wide; }
        { int wide = 7; struct tag { int a; } s = { 1 }; sum += wide + s.a; }
    }
    return sum;
}

/* An object of an inner block hides an enumerator again, whatever defined it. */
static int inner(void)
{
    int r = 0;
    { int p = 1, q = 2; enum { X = 1 }; r += p + q + X; }
    {
        typedef enum { A = 5 } T;
        T t = 0;
        { int A = 9; r = r * 10 + A + t; }
        { int B = A; r = r * 10 + B; }
        for (int A = 0; A < 2; A++) r += A;
    }
    { typedef enum { zz = 5 } T; { extern int zz; r += zz; } }
    { int D = 1; { typedef enum { D = 5 } T; r += D; } r += D; }
    return r;
}

/* An enumerator of the declaration itself. */
static int own(void)
{
    int r = 0;
    { enum { zz = 5 } x = zz; r += x; }
    { enum { zz = 6 }; { enum { zz = 7 } y = zz; r = r * 10 + y; } }
    { struct { int a; enum { wide = 8 } k; } s = { zz, wide }; r = r * 10 + s.a + s.k; }
    { enum { zz = 4 }; { int a = zz, zz = 9, b = zz; r = r * 10 + a + b; } }
    return r;
}

static int hidden(int n)
{
    enum { zz = 40 };
    int r = zz;
    if (n) {
        int zz = 100;
        r += zz;
        { extern int zz; r += zz; zz++; }
        r += zz;
    }
    { extern int zz; r += zz; }
    return r + zz;
}

int main(void)
{
    printf("%d %d %d %d\n", top(), calls(3) == 98 + (int)sizeof(int), block(3), hidden(1));
    printf("%d %d\n", inner(), own());
    printf("%d %d %ld\n", zz, arr[1], wide);
    return 0;
}
