enum { E1 = 3, E2 = 5 };
typedef int TI;
struct P { int x; int y; };
struct Q { struct P in; int arr[3]; int *p; };
union U { int i; char c[2]; };
struct B { unsigned a : 3; unsigned b : 5; int c; };
struct S { int m; };
struct FW;
struct FW *gfw;
struct FW { int q; int m; };
typedef struct P TP;
typedef volatile struct P VP;
int g1 = 4, ga[4] = { 1, 2, 3, 4 };
struct P gs = { 1, 2 };
struct P gar[2];
volatile struct P gvs;
int sink;
struct P mk(int a) { struct P r; r.x = a; r.y = a + 1; return r; }
int take(struct P p) { return p.x + p.y; }
int fn0(void)
{
    int r = 0;
    static int s;
    s = 6;
    {
        TP pp;
        pp.x = E1 + 9; pp.y = 3;
        const volatile struct P u = { 1, 2 };
        struct Q a;
        a.in.x = 1; a.arr[2] = 5; a.p = &sink;
        {
            union U pp;
            pp.i = E1 + s;
            static int sink2;
            sink2 = 1;
            {
                struct P gs2;
                gs2.x = sink2 & sink2 ^ pp.c[1]; gs2.y = 5;
                struct P r2[2];
                r2[0].x = 1; r2[1].y = 2;
                VP E2;
                E2.x = u.y;
                if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
            }
            for (int t = 0; t < 3; t++)
                {
                    struct Q b;
                    b.in.x = 1; b.arr[2] = 5; b.p = &sink;
                    union U g1;
                    g1.i = gs.y + b.in.x;
                    if (s) continue;
                }
        }
        switch (5 - g1 + gs.y & 3) {
        case 0:
            {
                int s = 1 & u.y;
                int cnt = gs.y * g1 | pp.x;
                if (sink > 3) goto L1;
                {
                    struct { int m; int w; } r2;
                    r2.m = a.in.x + s | cnt;
                    VP pp;
                    pp.x = gs.x;
                    TP cnt;
                    cnt.x = r * r - r2.m; cnt.y = 3;
                    sink += *a.p + r2.m;
                }
                L1: sink++;
            }
            break;
        case 1:
            { struct P *tp = &gs; tp = (struct P *)&u; sink += tp->x; }
        default:
            {
                struct B t;
                t.a = 5; t.b = 17; t.c = 3;
                VP u;
                u.x = 1;
                struct Q r2;
                r2.in.x = 1; r2.arr[2] = 5; r2.p = &sink;
                sink += take(gs);
            }
        }
    }
    gs = mk(gs.x * g1 * 6);
    {
        struct P E2;
        E2.x = r; E2.y = 4;
        if (sink > 1) goto L2;
        {
            const volatile struct P pp = { 1, 2 };
            struct P u[2];
            u[0].x = 1; u[1].y = 2;
            if (sink > 4) goto L3;
            {
                struct P u;
                u.x = r | 6 * E2.y; u.y = 6;
                sink += 3 - E2.x + pp.y;
                gs = mk(r);
                E2 = E2;
            }
            L3: sink++;
            if (r) {
                while (0) { union U d1; d1.i = 1; sink = d1.i; }
                if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
            }
            for (union U sink2 = { 0 }; sink2.i < 3; sink2.i++)
                sink += take(E2);
        }
        L2: sink++;
    }
    {
        struct { int m; int w; } E2;
        E2.m = gs.x;
        volatile struct P w;
        w.x = E1 + gs.x ^ s; w.y = 4;
        if (E2.m ^ g1) {
            if (sink > 9) goto L4;
            {
                struct P k;
                k.x = E2.m * s; k.y = 7;
                struct P b = { 5 * r, 7 };
                sink += sizeof(b);
                w = gs;
                0 ? sink++ : sink--;
            }
            L4: sink++;
            sink += take(gs);
        }
        {
            struct Q sink2;
            sink2.in.x = 1; sink2.arr[2] = 5; sink2.p = &sink;
            while (0) { union U d1; d1.i = 1; sink = d1.i; }
            for (int t = 0; t < 3; t++)
                sink += take(gs);
            if (sink > 4) goto L5;
            {
                struct Q b;
                b.in.x = 1; b.arr[2] = 5; b.p = &sink;
                if (0) { struct P d1; d1.x = 1; sink = d1.y; }
                sink += sizeof(w) + sizeof(struct P);
                if (0) { volatile struct P d1; d1.x = 1; sink = d1.y; }
            }
            L5: sink++;
        }
        r = s + E2.m * g1;
        B6: sink++;
        {
            TP u;
            u.x = E2.m & gs.x; u.y = 3;
            static int pp;
            pp = 3;
            union U q2;
            q2.i = sizeof(struct P) + gs.y ^ s * w.x;
            {
                static struct P t;
                t.x = sizeof(struct P) + 4 - s & u.x;
                for (;0;) { struct P d1; struct P *dp = &d1; dp->x = 2; }
                0 ? sink++ : sink--;
                if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                r += w.y;
            }
            sink += take(gs);
            switch (q2.i & 3) {
            case 0:
                {
                    static struct P gs2;
                    gs2.x = u.x - u.x + r;
                    struct FW b;
                    b.m = 3;
                    struct P g1 = { pp * gs.y - 4, 8 };
                    0 ? sink++ : sink--;
                    0 ? sink++ : sink--;
                    r = sizeof(E2);
                }
                break;
            case 1:
                gs = mk(pp * g1);
            default:
                {
                    int k = g1;
                    struct P a = { E2.m, 2 };
                    struct B g1;
                    g1.a = 5; g1.b = 17; g1.c = sizeof(q2);
                    while (0) { union U d1; d1.i = 1; sink = d1.i; }
                    while (0) { union U d1; d1.i = 1; sink = d1.i; }
                    sink += sizeof(u) + sizeof(struct P);
                    0 ? sink++ : sink--;
                }
            }
            s ^= E1 + q2.c[1];
        }
        if (sink < 5) goto B6;
    }
    for (;0;) { struct P d1; struct P *dp = &d1; dp->x = 2; }
    return r + sink;
}
int fn1(int k, int s)
{
    int r = 0;
    static int q2;
    q2 = 6;
    B7: sink++;
    {
        struct P gs2;
        { int y2 = gs.x; int z[2]; z[0] = gs.x; z[1] = gs.y; sink += y2 + z[1] + sizeof gs; }
        gs2.x = 1; gs2.y = 2;
        if (0) { struct P d1; d1.x = 1; sink = d1.y; }
    }
    if (sink < 4) goto B7;
    B8: sink++;
    {
        struct P a;
        a.x = r; a.y = 5;
        struct P u;
        { int y2 = gs.x; int z[2]; z[0] = gs.x; z[1] = gs.y; sink += y2 + z[1] + sizeof gs; }
        u.x = 1; u.y = 2;
        struct P E2;
        { int y2 = a.x; int z[2]; z[0] = a.x; z[1] = a.y; sink += y2 + z[1] + sizeof a; }
        E2.x = 1; E2.y = 2;
        B9: sink++;
        {
            struct P *g1 = &gs;
            g1->x = sizeof(s);
            const volatile struct P w = { 1, 2 };
            struct FW k;
            k.m = w.y + s | E2.y;
            for (volatile struct P cnt = { 0, 1 }; cnt.x < 3; cnt.x++)
                {
                    static struct P r2;
                    r2.x = 1;
                    if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                }
            if (sink > 5) goto L10;
            {
                static struct P r2;
                r2.x = u.x + gs.y;
                typedef struct P BT0;
                BT0 pp;
                pp.x = sizeof(struct P) + r + k.m; pp.y = 1;
                struct S s;
                s.m = q2 ^ u.y ^ u.x;
                for (;0;) { struct P d1; struct P *dp = &d1; dp->x = 2; }
                while (0) { union U d1; d1.i = 1; sink = d1.i; }
                sink += sizeof(g1) + sizeof(struct P);
            }
            L10: sink++;
        }
        if (sink < 4) goto B9;
        {
            struct P b;
            { int y2 = gs.x; int z[2]; z[0] = gs.x; z[1] = gs.y; sink += y2 + z[1] + sizeof gs; }
            b.x = 1; b.y = 2;
            struct P t;
            t.x = E1 + E2.y; t.y = 8;
            TP k;
            k.x = 4 ^ 6 & E2.x; k.y = 3;
            g1 += E2.x;
            for (volatile struct P g1 = { 0, 1 }; g1.x < 3; g1.x++)
                {
                    struct P cnt = { u.x, 0 };
                    if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                    sink += take(a);
                }
        }
        {
            int E2 = u.x ^ gs.y | 4;
            struct P t;
            t.x = 1 - E2 + r; t.y = 5;
            {
                volatile struct P E2;
                E2.x = gs.x; E2.y = 4;
                if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                sink += s;
            }
            u = t;
            t = mk(0 * a.y | t.x);
            if (sink > 1) goto L11;
            {
                struct P b;
                b.x = q2; b.y = 5;
                struct P q2;
                q2.x = 1 | k ^ 7; q2.y = 6;
                0 ? sink++ : sink--;
                while (0) { union U d1; d1.i = 1; sink = d1.i; }
            }
            L11: sink++;
        }
        sink += a.y ^ g1;
    }
    if (sink < 3) goto B8;
    {
        struct P t;
        t.x = sizeof(s); t.y = 6;
        union U a;
        a.i = k;
        struct P *sink2 = &gs;
        sink2->x = 9 * a.i;
        if (2 & r ^ a.c[1]) {
            t = mk(r);
            for (union U gs2 = { 0 }; gs2.i < 3; gs2.i++)
                {
                    struct S cnt;
                    cnt.m = a.c[1];
                    struct P g1[2];
                    g1[0].x = 1; g1[1].y = 2;
                    static int w;
                    w = 8;
                    if (sizeof(q2)) continue;
                }
        }
        sink += sizeof(sink2) + sizeof(struct P);
        switch (sizeof(struct P) + a.c[0] & 3) {
        case 0:
            {
                struct P a = gs;
                gs = mk(r);
                a = a;
                {
                    struct P *u = &gs;
                    u->x = t.y + k ^ a.y;
                    struct P gs2[2];
                    gs2[0].x = 1; gs2[1].y = 2;
                    const volatile struct P t = { 1, 2 };
                    sink += take(a);
                    if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                }
                switch (a.x + 7 & 3) {
                case 0:
                    {
                        struct B sink2;
                        sink2.a = 5; sink2.b = 17; sink2.c = gs.y | s * r;
                        struct P q2[2];
                        q2[0].x = 1; q2[1].y = 2;
                        typedef struct P BT0;
                        BT0 E2;
                        E2.x = sizeof(g1); E2.y = 1;
                        while (0) { union U d1; d1.i = 1; sink = d1.i; }
                    }
                    break;
                case 1:
                    sink2->x += sink2->x - 0;
                default:
                    {
                        struct FW cnt;
                        cnt.m = 2;
                        struct P sink2;
                        sink2.x = a.y; sink2.y = 3;
                        if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                        0 ? sink++ : sink--;
                    }
                }
            }
            break;
        case 1:
            t = gs;
        default:
            {
                struct P w;
                w.x = sizeof(struct P) + r; w.y = 3;
                struct P cnt = gs;
                w = gs;
                sink += take(w);
                switch (E1 + k & 3) {
                case 0:
                    {
                        struct P r2 = t;
                        sink += take(r2);
                        0 ? sink++ : sink--;
                    }
                    break;
                case 1:
                    sink += cnt.x & sink2->y | sink2->y;
                default:
                    {
                        struct P q2[2];
                        q2[0].x = 1; q2[1].y = 2;
                        if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }
                    }
                }
            }
        }
        t = t;
    }
    if (sink > 5) goto L12;
    {
        static int b;
        b = 0;
        struct FW t;
        t.m = E1 + gs.y & 1;
        switch (q2 | g1 & 3) {
        case 0:
            {
                struct P w;
                w.x = t.m; w.y = 6;
                if (0) { struct P d1; d1.x = 1; sink = d1.y; }
                {
                    struct P t;
                    { int y2 = gs.x; int z[2]; z[0] = gs.x; z[1] = gs.y; sink += y2 + z[1] + sizeof gs; }
                    t.x = 1; t.y = 2;
                    struct P s;
                    { int y2 = w.x; int z[2]; z[0] = w.x; z[1] = w.y; sink += y2 + z[1] + sizeof w; }
                    s.x = 1; s.y = 2;
                    struct P u;
                    u.x = r ^ t.x * w.x; u.y = 1;
                    0 ? sink++ : sink--;
                    sink += take(s);
                }
                {
                    const volatile struct P cnt = { 1, 2 };
                    struct S g1;
                    g1.m = q2 + t.m;
                    static struct P u;
                    u.x = cnt.y;
                    if (0) { struct P d1; d1.x = 1; sink = d1.y; }
                }
            }
            break;
        case 1:
            sink += sizeof(struct P) + q2 & r & t.m;
        default:
            {
                struct S { int m; int w; } b;
                b.m = k;
                volatile struct P gs2;
                gs2.x = q2 * q2; gs2.y = 1;
                struct B t;
                t.a = 5; t.b = 17; t.c = gs.y;
                { struct P *tp = &gs; tp = (struct P *)&gs2; sink += tp->x; }
            }
        }
        for (;0;) { struct P d1; struct P *dp = &d1; dp->x = 2; }
    }
    L12: sink++;
    0 ? sink++ : sink--;
    return r + sink;
}
int main(int argc, char **argv) { return argc + fn0() + fn1(1, 1); }
