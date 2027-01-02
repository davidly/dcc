/* A member with more than MAX_ARRAY_DIMS (12) dimensions keeps no row geometry
 * (the struct parser records that many bounds), so a row of it is declined
 * rather than lowered with a wrong stride. */
struct B {
    char m[1][1][1][1][1][1][1][1][2][2][2][2][3];
};

static int sc(const char *p)
{
    return p[0] + p[1];
}

int main(void)
{
    struct B b;

    return sc(b.m[0][0][0][0][0][0][0][0][0][0][1]);
}
