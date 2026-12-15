typedef short grid[2][3];
typedef int vec[4];
int main(void)
{
    grid a;
    vec b;
    short c[2][3];
    int d[4];
    a[1][1] = 1; b[1] = 2; c[1][1] = 3; d[1] = 4;
    return a[1][1] + b[1] + c[1][1] + d[1];
}
