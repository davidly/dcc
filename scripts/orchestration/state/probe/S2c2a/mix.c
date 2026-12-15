int printf(const char *, ...);
int main(int argc, char **argv)
{
    int n = argc + 3;
    {
        static int s = 7;
        int vla[n];
        int i;
        for (int j = 0; j < 2; j++) { vla[j] = j + s; }
        for (i = 0; i < 2; i++) { int t = vla[i]; s += t; }
        printf("%d\n", s);
    }
    return 0;
}
