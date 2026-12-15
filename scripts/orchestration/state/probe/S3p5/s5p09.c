/* name conflation in the write-dependency group: a global read by the array writes, a later local of the same spelling with wide writes */
unsigned char ug;
int wg;
int sink;

int d1(void)
{
    int a[10];
    int i;

    a[0] = ug;
    a[1] = 7;
    sink = a[0] + a[1];
    {
        int ug;
        ug = 300;
        sink += ug;
    }
    return sink;
}

/* the dependency is an earlier live local (no init) and a later inner local reuses the spelling with a wide write */
int d2(void)
{
    int a[10];
    int e;

    e = 4;
    a[0] = e;
    a[1] = 7;
    sink = a[0] + a[1];
    {
        int e;
        e = 300;
        sink += e;
    }
    return sink;
}

/* counter written from a byte global; later local of the same spelling written wide */
int d3(void)
{
    int i;

    for (i = ug; i < 10; i++)
        sink += i;
    {
        int ug;
        ug = 500;
        sink += ug;
    }
    return sink;
}

/* scalar register var with a dependency */
int d4(void)
{
    register int r;

    r = ug;
    sink += r;
    {
        int ug;
        ug = 500;
        sink += ug;
    }
    return sink;
}

/* wide global dependency, later byte local of the same spelling */
int d5(void)
{
    int a[10];

    a[0] = wg;
    a[1] = 7;
    sink = a[0] + a[1];
    {
        unsigned char wg;
        wg = 3;
        sink += wg;
    }
    return sink;
}

int main(void)
{
    return d1() + d2() + d3() + d4() + d5();
}
