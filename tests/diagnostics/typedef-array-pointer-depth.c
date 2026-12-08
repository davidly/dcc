/* A pointer to a pointer, or an array of pointers, over an array typedef keeps
 * no row geometry: it is declined rather than compiled with the wrong shape
 * (BUG-151). A single pointer (`v4 *p`) is supported. */
typedef short v4[4];
typedef short grid[2][3];

int main(void)
{
    v4 a;
    v4 *pv = &a;
    v4 **ppv = &pv;
    v4 *va[3];
    grid *pa[2];

    return (**ppv)[1] + (int)sizeof pa + (int)sizeof va;
}
