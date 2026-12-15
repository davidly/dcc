#define LONGNAME_VARIABLE_ABCDEFGHIJKLMNOPQRSTUVWXYZ 1234
#define A_LOT LONGNAME_VARIABLE_ABCDEFGHIJKLMNOPQRSTUVWXYZ + LONGNAME_VARIABLE_ABCDEFGHIJKLMNOPQRSTUVWXYZ
#define SHORT 1
int sp(int v)
{
    int a = A_LOT;
    {
        int b = A_LOT + SHORT;
        a += b;
        {
            int c = SHORT, d = A_LOT;
            a += c + d;
        }
    }
    for (int i = SHORT; i < A_LOT; i += 1000) {
        int e = SHORT;
        a += e + i;
    }
    return a + v;
}
int main(void) { return sp(1); }
