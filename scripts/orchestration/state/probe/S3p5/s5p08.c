/* old reads a global by name where the identity is a later local of the same spelling */
int xg;
unsigned char ug;
int xh;

int c1(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++)
        t += i;
    {
        unsigned char xg;
        xg = i;
        t += xg;
    }
    return t;
}

/* reverse: the global is a byte, the later local is wide; old trusts the global */
int c2(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++)
        t += i;
    {
        int ug;
        ug = i;
        t += ug;
    }
    return t;
}

/* the dependency is an earlier live local with an initialiser, shadowed later by a plain one */
int c3(void)
{
    int t = 0;
    int xh2 = 5;
    int i;

    for (i = 0; i < 10; i++)
        t += i;
    xh2 = i;
    {
        int xh2;
        xh2 = i;
        t += xh2;
    }
    return t + xh2;
}

/* the same spelling as global (non-byte) is read in the loop but a later inner declaration of that spelling is a byte */
int c4(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++)
        xh = i;
    {
        unsigned char xh;
        xh = 3;
        t += xh;
    }
    return t;
}

int main(void)
{
    return c1() + c2() + c3() + c4();
}
