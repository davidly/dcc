int dz(int v)
{
    int r = 0;
    if (v) {
        int a = 1;
        r += a;
    } else {
        int a = 2;
        r += a;
    }
    if (v > 1)
        for (int i = 0; i < 2; i++)
            for (int j = 0; j < 2; j++) {
                int k = i + j;
                r += k;
            }
    while (r < 100) { int w = r; r += w + 1; if (r > 5) break; }
    switch (v) {
    case 0: { int s = 1; r += s; break; }
    case 1: { int s = 2; r += s; }
    case 2: { int s = 3; r += s; break; }
    }
    return r;
}
int main(void) { return dz(1); }
