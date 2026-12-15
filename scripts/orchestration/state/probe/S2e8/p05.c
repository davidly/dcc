int main(int b)
{
    int r = 0;
    switch (b) {
    case 0: ;
        static union T3 { int f0 : 3; int f1; } v4;
        union T3 u5;
        v4.f1 = u5.f1;
        break;
    default: break;
    }
    return r;
}
