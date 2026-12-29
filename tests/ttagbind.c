/* Tags and enumerators defined anywhere in a block's declarations. */
#include <stdint.h>
#include <stdio.h>

enum { B = 9 };

static int16_t mention(int16_t n)
{
    int16_t r = 0;
    { struct S *p; struct S { int16_t a; } s; p = &s; s.a = n; r += p->a; }
    { struct L { struct M *m; int16_t k; } l; struct M { int16_t z; } m; m.z = n; l.m = &m; r += l.m->z; }
    { struct S; struct S *p; struct S { int16_t a, b; } s; p = &s; s.b = n; r += p->b + (int16_t)sizeof(*p); }
    return r;
}

static int16_t bound(int16_t n)
{
    int16_t r = 0;
    { struct { int16_t a[sizeof(struct { char q[3]; })]; int16_t z; } s; s.a[2] = n; s.z = 40; r += s.a[2] + s.z; }
    { struct { char a[sizeof(struct { int16_t q, w; })][2]; int16_t z; } s; s.z = 5; s.a[3][1] = 1; r += (int16_t)sizeof s + s.z + s.a[3][1]; }
    { int16_t a[sizeof(struct { int16_t q; int16_t z; })]; a[2] = n; r += a[2] + (int16_t)sizeof a; }
    { struct A { int16_t x; } a, b[sizeof(struct Z { int16_t y, z; })]; struct Z c; c.z = n; b[3].x = 2; a.x = 1; r += b[3].x + a.x + c.z; }
    return r;
}

static int16_t enums(int16_t n)
{
    int16_t r = 0;
    { enum { SZ = sizeof(int16_t) } sz = SZ; r += sz; }
    { enum { SZ = sizeof(char) } sz; int16_t q = 1; sz = SZ; r += sz + q; }
    { enum { X = sizeof(struct { char c[7]; }), Z } v = Z; r += v + X; }
    { const enum { W = (int16_t)sizeof(char) } w = W, *p = &w; r += *p; }
    { struct A { enum { P1, P2 } p; int16_t a[P2 + 1]; } a[P2 + 2], *p = a; p[1].a[1] = n; r += p[1].a[1]; }
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    /* GCC rejects enumerator definitions in a for initializer. */
    {
        enum loop_enum { Q = 1 };
        for (enum loop_enum B = Q; (int16_t)B < n; ++B) r += B;
    }
#else
    for (enum { Q = 1 } B = Q; (int16_t)B < n; ++B) r += B;
#endif
    { enum { Q = 1 } B = Q; r += B; }
    { enum { A = 1 } x = A; { enum { A = 2 } x = A; r += x; } r += x + A; }
    return r + B;
}

static int16_t calls(int16_t n)
{
    int16_t r = 0;
    { struct { int16_t (*cb)(int16_t, char *); int16_t v; } s = { 0, 2 }; r += s.v + (s.cb == 0); }
    { struct { int16_t (*cb)(int16_t); int16_t v; } s; s.cb = mention; s.v = n; r += s.cb(s.v); }
    for (struct { int16_t i, s; } t = { 0, 1 }; t.i < n; t.i++) { t.s *= 2; r += t.s; }
    { static struct { int16_t a[2]; } s = { { 1, 2 } }; s.a[0]++; r += s.a[0]; }
    { struct { struct { struct { int16_t z; } c; } b; } a; a.b.c.z = n; r += a.b.c.z; }
    { int16_t m = n; struct { char c[sizeof(m)]; } s; r += (int16_t)sizeof s; }
    return r;
}

int main(void)
{
    printf("%d %d\n", mention(3), mention(40));
    printf("%d %d\n", bound(3), bound(40));
    printf("%d %d\n", enums(3), enums(6));
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int first = calls(3);
    printf("%d %d\n", first, calls(4));
#else
    printf("%d %d\n", calls(3), calls(4));
#endif
    return 0;
}
