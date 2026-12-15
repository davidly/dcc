struct S { int a; int b; };
int b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
struct S sv[3] = { {1, 2}, {3, 4}, {5, 6} };
char cb[4] = { 'a', 'b', 'c', 'd' };
int f(int argc)
{
    int cnt = argc;
    static int r = 9;
    static int sa[3] = { 1, 2, 3 };
    static struct S ss = { 4, 5 };
    for (int *r = b + 3; r < b + 5; r++) cnt += *r;
    for (int *sa = b + 1; sa < b + 3; sa++) cnt += *sa;
    for (struct S *ss = sv; ss < sv + 2; ss++) cnt += ss->b;
    return cnt + r + sa[1] + ss.a;
}
int main(int argc, char **argv) { return f(argc); }
