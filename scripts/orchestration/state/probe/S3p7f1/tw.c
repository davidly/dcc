struct pair { int m; };

int hides_param(int n, struct pair p)
{
    unsigned char q = n;

    q += 4;
    return q;
}

unsigned long add_wide(unsigned a, unsigned long b)
{
    unsigned t = a;

    t += 7;
    return (unsigned long)t + b;
}
