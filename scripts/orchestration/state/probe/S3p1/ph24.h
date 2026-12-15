/* second fragment, included inside nested blocks, with a macro defined inside */
#define INNER 5
int k2 = INNER;
k2 += INNER;
{
    int z = INNER;
    k2 += z;
}
#undef INNER
