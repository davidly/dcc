int sw(int v)
{
    int r = 0;
    switch (v) {
        int q;
    case 1:
        q = 11;
        r = q;
        break;
    case 2: {
        int q = 22;
        r = q;
        break;
    }
    default:
        q = 33;
        r = q;
    }
    while (v-- > 0) {
        int t = v;
        r += t;
    }
    do {
        int t = 2;
        r += t;
    } while (r < 5);
    return r;
}
int main(void) { return sw(2); }
