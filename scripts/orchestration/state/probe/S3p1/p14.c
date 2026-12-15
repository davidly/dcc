int df(int v)
{
    int r = 0;
#define STEP 2
    int a = STEP;
#undef STEP
#define STEP 3
    {
        int b = STEP;
        r += a + b;
    }
#ifdef FLIP
#undef FLIP
    int c = 1;
#else
#define FLIP 1
    int c = 2;
#endif
    r += c;
#ifndef ONCE
#define ONCE
    int d = 10;
    r += d;
#endif
    return r + v + __LINE__;
}
int main(void) { return df(1) + df(2); }
