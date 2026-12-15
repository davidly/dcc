struct P2 { short a, b; };
int main(void)
{
    struct P2 v[2] = { 1, {2}, 3, 4 };
    return v[0].b;
}
