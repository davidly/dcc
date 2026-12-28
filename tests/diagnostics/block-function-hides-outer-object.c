/* A block function that hides an outer block's object is rejected, not called
 * through the object (BUG-281). */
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
    return r;
}
