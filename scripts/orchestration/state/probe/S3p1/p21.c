#define NAME(a, b) a ## b
#define TWO(x) int NAME(x, 1) = 1, NAME(x, 2) = 2
#define OPEN {
#define CLOSE }
#define SQ(x) ((x) * (x))
int mp(int v)
{
    int r = SQ(v);
    OPEN
        TWO(p);
        r += p1 + p2;
        OPEN
            TWO(q);
            r += q1 + SQ(q2);
        CLOSE
    CLOSE
    OPEN
        TWO(p);
        r += p1 - p2;
    CLOSE
    return r;
}
int main(void) { return mp(2); }
