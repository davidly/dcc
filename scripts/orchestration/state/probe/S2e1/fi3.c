int g;
int f1(int a)
{
    for (int i = 0; ; i++) {
        if (i > a)
            return i;
        g += i;
    }
}

int f2(int a)
{
    for (int i = 0; 1; i++) {
        if (i > a)
            return i + g;
    }
    return 0;
}

int f3(int a)
{
    int t = 0;
    for (int i = 0; i < 3; i++)
        t += i * a;
    for (int i = 0; i < 4; i++) {
        if (a) t += i;
        else t -= i;
    }
    for (int i = 0; i < 2; ++i) { t += i; { int i = t; g += i; } }
    return t;
}

int f4(int a)
{
    return a;
    for (int i = 0; i < a; i++)
        g += i;
    return 0;
}

int f5(int a)
{
    int t = 0;
    if (a > 100) {
        for (int i = 0; i < a; i++) t += i;
    } else {
        for (int i = 0; i < 2; i++) t += i;
    }
    if (0) {
        for (int i = 0; i < a; i++) t += i;
    }
    while (a--) {
        for (int i = 0; i < 4; i++) { t += i; if (t > 9) break; }
    }
    do {
        for (int i = 0; i < 4; i++) { if (t > 9) continue; t += i; }
    } while (t < 5);
    return t;
}

int f6(int a)
{
    int t = 0;
top:
    for (int i = 0; i < 3; i++) {
        t += i;
        if (t > a) goto out;
    }
    t++;
    goto top;
out:
    return t;
}

int f7(int a)
{
    int t = 0;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < 2; i++)
                t += i + k;
    for (int i = 0; i < 2; i++)
        ;
    for (int i = 0; i < 5; i++) { }
    for (int i = 0; i < 6; i++) { t += i; i++; }
    return t;
}

int main(int argc, char **argv)
{
    return f1(argc) + f2(argc) + f3(argc) + f4(argc) + f5(argc) + f6(argc) + f7(argc);
}
