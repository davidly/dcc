/* VLAs with goto out of scope: forward-goto fixup labels consume label ids */
#include <stdio.h>

static int vla_out(int n)
{
    int r = 0;

    {
        int a[n];
        int i;
        for (i = 0; i < n; i++)
            a[i] = i;
        if (a[n - 1] > 2)
            goto leave;
        r = a[0];
    }
    r += 100;
leave:
    return r;
}

static int vla_back(int n)
{
    int r = 0;
top:
    {
        int b[n + 1];
        b[0] = r;
        if (r < 3) {
            r++;
            goto top;
        }
        r += b[0];
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", vla_out(4), vla_back(2));
    return 0;
}
