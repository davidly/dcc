int g;
int n;
int sum(int a, int b)
{
    int t = 0;
    {
        for (int i = 0; i < a; i++) {
            int u = i + b;
            t += u;
            { int i = 7; t += i; }
        }
        for (int i = 3; i < b; i++) t += i;
        for (unsigned char c = 0; c < 5; c++) t += c;
        for (int i = 0, j = a; i < j; i++, j--) t += i * j;
        for (int i = a ? 1 : 2; i < 4; i++) t += i;
        for (int i = 0; i < 4 && t < 100; i++) t += i;
    }
    return t;
}
int main(int argc, char **argv)
{
    return sum(argc, 4);
}
