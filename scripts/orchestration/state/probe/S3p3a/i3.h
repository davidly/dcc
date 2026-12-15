struct { int q; char r; } h;
h.q = k;
h.r = 2;
acc += h.q + h.r;
{
    union { int i; char c[2]; } u;
    u.i = k;
    acc += u.c[0];
}
