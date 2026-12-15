/* D1 alone: wrong result. Expected 0xfce0 (an unsigned 16-bit shift), D1 gives 0x7fce0. */
long r;

long shift_long_count(unsigned a, long b)
{
    { unsigned ka = a; long kb = b; return (long)(ka << kb); }
}

int main(void)
{
    r = shift_long_count(65436U, 3L);
    return r == 0xfce0L ? 0 : 1;
}
