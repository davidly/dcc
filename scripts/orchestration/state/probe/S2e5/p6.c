/* Unreachable declarations with float/volatile/const locals: named NOPs */
volatile int vsink;
float fsink;
int isink;

int n1(int g)
{
    if (0) {
        float d = 0.0f;
        if (0.001f / d)
            return 2;
    }
    return g;
}

int n2(int g)
{
    while (0) {
        float d = 1.5f;
        fsink = d + g;
        {
            float d = 2.5f;
            d += 1;
            fsink = d;
        }
    }
    return g;
}

int n3(int g)
{
    return g;
    {
        float d = 3.0f;
        volatile int v = 4;
        const int c = 5;
        fsink = d;
        vsink = v + c;
    }
}

int n4(int g)
{
    goto done;
    {
        float d = 3.0f;
        for (float e = 0; e < 2; e += 1)
            fsink += e + d;
        for (volatile int i = 0; i < g; ++i)
            vsink += i;
    }
done:
    return g;
}

int n5(int g)
{
    if (1) {
        float d = 1.0f;
        fsink = d;
    } else {
        float d = 2.0f;
        volatile int v = 3;
        fsink = d + v;
        isink = (int)d;
    }
    for (;;) {
        float d = 7.0f;
        if (g) break;
        fsink += d;
        g = 1;
    }
    return g;
}

int n6(int g)
{
    switch (g) {
    case 0:
        return 1;
        {
            float d = 4.0f;
            fsink = d;
        }
    default:
        break;
    }
    do {
        float d = 5.0f;
        fsink = d;
    } while (0);
    return g;
}
