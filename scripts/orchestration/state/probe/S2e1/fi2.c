int i;
int g;
int sink(int v) { g += v; return g; }

int f1(int a, int b)
{
    int t = 0;
    for (int i = a ? 1 : 2; i < 5; i++)
        t += i;
    for (int i = 0; i < 5 && t < 50; i++)
        t += i * b;
    for (int i = 0; i < 5 || t < 3; i++)
        t += i;
    for (int i = 0; i < (a ? 4 : 5); i++)
        t += i;
    for (int i = 0; i < 4; i += (b ? 1 : 2))
        t += i;
    for (int i = 0; i < 4; i++)
        t += (i ? i : 3) + (a && i);
    return t + i;
}

int f2(int a, int b)
{
    int t = 0;
    int i = 9;
    for (int i = 0, j = i ? 1 : 2; i < 3; i++)
        t += i + j;
    for (int i = 0, j = a && b; i < 3; i++)
        t += i + j;
    for (int j = 1, i = j ? 2 : 3; i < 6; i++)
        t += i + j;
    return t + i;
}

int f3(int a)
{
    int t = 0;
    for (int i = 0; i < 3; i++)
        for (int i = 0; i < 3; i++)
            t += i;
    for (int i = 0; i < 3; i++) {
        for (int j = i; j < 3; j++) {
            int i = j;
            t += i;
        }
        t += i;
    }
    for (int i = 0; i < 3; i++) t += i;
    for (int i = 0; i < 3; i++) t += i;
    switch (a) {
    case 1:
        for (int i = 0; i < 3; i++) t += i;
        break;
    default:
        for (int i = 5; i > 0; i--) { if (i == 2) break; t += i; }
    }
    return t;
}

int f4(int a)
{
    int t = 0;
    for (unsigned char c = 0; c < 5; c++) t += c;
    for (signed char c = 0; c < 5; c++) t += c;
    for (short s = 0; s < 5; s++) t += s;
    for (unsigned short s = 0; s < 5; s++) t += s;
    for (long l = 0; l < 5; l++) t += (int)l;
    for (unsigned long l = 0; l < 5; l++) t += (int)l;
    for (unsigned u = 0; u < 5u; u++) t += (int)u;
    for (char c = 3; c > 0; c--) t += c * a;
    for (register int r = 0; r < 5; r++) t += r;
    return t;
}

int main(int argc, char **argv)
{
    return f1(argc, 2) + f2(argc, 3) + f3(argc) + f4(argc);
}
