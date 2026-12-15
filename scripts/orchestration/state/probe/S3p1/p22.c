int ln(int v)
{
    int a = __LINE__;
    {
        int b = __LINE__ + a;
        a += b;
    }
#line 100
    {
        int c = __LINE__;
        a += c;
    }
    return a + v + (int)sizeof(__FILE__);
}
int main(void) { return ln(1); }
