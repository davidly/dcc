struct P2 { short a, b; };
struct W { struct P2 p[2][2]; short k; };
int main(void)
{
    struct W w = { .p.a = 1 };
    return w.k;
}
