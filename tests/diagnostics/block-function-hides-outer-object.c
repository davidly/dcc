/* A block function that hides an outer block's pointer, or that is used as a
 * value, is rejected, not taken for the object (BUG-281). */
int inc(int x) { return x + 1; }
int dbl(int x) { return x * 2; }

int main(void)
{
    int r = 0;

    {
        int (*inc)(int) = dbl;

        {
            extern int inc(int);
            r = inc(3);
        }
    }
    {
        int inc = r;

        {
            extern int inc(int);
            int (*p)(int);
            p = inc;
            r = inc(1) + (*inc)(2);
        }
    }
    return r;
}
