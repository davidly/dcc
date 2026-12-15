/* hoisted twin of S2d1/p2.c: the block local moved to function scope */
unsigned char s;

unsigned long f(unsigned char a)
{
    unsigned char k = a;
    unsigned long h;
    k = 3;
    h = 0;
    h = h * 31 + (unsigned long)s;
    h = h * 31 + (unsigned long)k;
    return h;
}

int main(void)
{
    return (int)f(2);
}
