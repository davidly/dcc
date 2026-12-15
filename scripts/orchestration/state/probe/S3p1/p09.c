int nr(int n)
{
    register int i, j;
    unsigned char small[8];
    int big[200];
    int s = 0;
    for (i = 0; i < 8; i++) small[i] = (unsigned char)i;
    for (int k = 0; k < 10; k++) s += k;
    for (j = 0; j < 8; j++) s += small[j];
    for (i = 0; i < 200; i++) big[i] = i;
    { int cnt[4]; int m; for (m = 0; m < 4; m++) cnt[m] = m; s += cnt[3]; }
    return s + big[n];
}
int main(void) { return nr(3); }
