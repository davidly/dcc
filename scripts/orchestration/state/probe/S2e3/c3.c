extern int g[4];
int use(int x);
typedef int (*row3)[3];
typedef int *ip;
int main(void)
{
    int r = 0;
    {
        int m[2][3];
        int *a = g, b[3], **q = &a; b[0]=1; r += **q + b[0];
    }
    return r;
}
