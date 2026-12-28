/* A3: token-scan block-decl table: hides (shadowing), is_array bit and
 * reversed-subscript ordering over pending nested-block declarations. */
int x;
int y[4];

void f(void)
{
    int i;
    i = 0;
    {
        int x;
        int arr[3];
        int v;
        v = 0;
        x = 1;
        arr[i] = x;
        i = arr[i];
        0[arr] = v;
    }
    i = x;
}
