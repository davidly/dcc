/* A member with more than four dimensions keeps no row geometry (the struct
 * parser records four bounds), so a row of it is declined rather than lowered
 * with a wrong stride. */
struct B {
    char m[2][2][2][2][3];
};

static int sc(const char *p)
{
    return p[0] + p[1];
}

int main(void)
{
    struct B b;

    return sc(b.m[0][0][1]);
}
