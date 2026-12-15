/* macro invoked before the function (no splice in body) and inside a large body, plus defaults */
#define OUT(x) (g += (x))
int g;
int f(int n)
{
    int s = 0;
    for (int i = 0; i < 3; i++) {
        int t = i * n;
        OUT(t);
        for (int i = 0; i < 2; i++)
            OUT(i);
        s += t;
    }
    switch (n) {
    case 1: {
        int u = 4;
        s += u;
        break;
    }
    default: {
        int u = 5;
        OUT(u);
        s += u;
    }
    }
    return s;
}
int main(void)
{
    return f(3) + g;
}
