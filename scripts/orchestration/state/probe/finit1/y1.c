struct P2 { short a, b; };
struct W { short pre; struct P2 p[2][2]; short post; };
int main(void)
{
    struct W v = { 100, {1, {2}}, 200 };
    return v.p[0][0].b;
}
