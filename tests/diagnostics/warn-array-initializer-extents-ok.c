/* Passing controls for the file-scope excess-element checks: sized arrays
 * (exact, partial, nested, designated, string-initialized) and omitted-extent
 * arrays must still compile silently. Any diagnostic here means the excess
 * bound in dcc_global_init.c fires on valid code.
 * Expected: clean compile, no diagnostics (empty baseline). */
int a[2] = { 11, 22 };
int b[3] = { 1 };
int c[2] = { [1] = 4 };
int d[2][2] = { { 1, 2 }, { 3, 4 } };
int e[2][2] = { 1, 2, 3, 4 };
int f[2][3] = { { 1, 2 }, { 3 } };
char g[] = "hi";
char h[4] = "hi";
int i[] = { 1, 2, 3 };
int j[][2] = { { 1, 2 }, { 3, 4 } };
static int k[1] = { 5 };

void fn(void)
{
    static int s[2] = { 7, 8 };
    int auto_arr[2] = { 3, 4 };
}

int main(void)
{
    int t = a[1] + b[2] + c[1] + d[1][0];
    return t + e[1][1] + f[1][2] + g[1] + h[1] + i[2] + j[1][1] + k[0];
}