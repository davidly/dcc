/* macro used as array bound and loop limit */
#define N 4
#define ARR(name) int name[N]
int f(int n)
{
    int s = 0;
    {
        ARR(buf);
        int i;
        for (i = 0; i < N; i++)
            buf[i] = i + n;
        for (int j = 0; j < N; j++)
            s += buf[j];
    }
    return s;
}
int main(void)
{
    return f(1);
}
