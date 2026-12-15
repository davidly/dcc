#include <stdio.h>
extern int puts(const char *);
extern int ext_fn(int);
int tabx[3] = { 1, 2, 3 };
int tabi[] = { 7, 8, 9 };
int arr_g[3] = { 4, 5, 6 };
static int sg = 4;

int f(int n)
{
    int acc = 0;
    puts("first-string");
    sg = n;
    {
        enum { a = 1 };
        for (long a = 0; a < n; a++) {
            struct pt { int x; } p1; p1.x = 3; acc += p1.x;
            acc += (int)a;
        }
    }

    {
        static int cnt = 2;
        struct pt { long y; } p2;
        typedef long ty;
        int zed = 4;
        ty c2 = n;
        p2.y = c2;
        acc += (int)p2.y + cnt + zed;
    }
    puts("last-string");
    return acc;
}

int g(int n)
{
    static int cnt = 7;
    puts("last-string");
    puts("dup-first");
    return cnt + sg + n;
}

int h(int n)
{
    int vla[3];
    vla[0] = n;
    puts("g-string");
    return vla[0];
}

int late_g = 5;
int late_fn(int x) { return x + 1; }
static int stat_fn(int x) { return x * 2; }
int ext_fn(int x) { return x; }
int main(void) { printf("%d\n", f(2) + g(1) + h(1)); return 0; }
