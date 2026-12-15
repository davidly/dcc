int g = 5;
int f2(int a, int b)
{
    int s = a;
    {
        int a = b;
        int t = a + s;
        {
            int s = t, a = s + 1;
            t = a;
        }
        s += t;
    }
    for (int i = 0; i < 3; i++) {
        int s = i;
        a += s;
    }
    for (int i = 1, j = i + 1; i < 3; i++)
        for (int i = j; i < 4; i++)
            s += i;
    return s + a + g;
}
int main(void) { return f2(1, 2); }
