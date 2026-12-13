#include <stdio.h>
#include <stdint.h>

/* A local's scope starts after its declarator: a use before a later
 * same-block declaration of the same name is the file-scope object. */

int8_t gb = 77;
int32_t gl = 1000;
int32_t ga[3] = { 10, 20, 30 };
struct S { int32_t a; int16_t b; };
struct S gs = { 7, 9 };
int32_t gn = 77;
int32_t gp = 4;
int16_t gc0 = 3;
int16_t gc1 = 4;
/* 61, 62, 63 and 61 characters; the lexer accepts up to 63 */
int32_t vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 1000;
int32_t waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 2000;
int32_t zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 3000;
int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1 = 30;
int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2 = 40;

static int32_t fn(int32_t a) { return a + 1; }
static int id16(int v) { return v; }

static int32_t byte_ptr(int32_t q)
{
    q = (int32_t)gb;
    int32_t *gb = &q;
    return *gb;
}

static int32_t scalar(int32_t q)
{
    q = q + gl;
    int32_t gl = q * 2;
    return gl + q;
}

static int32_t narrow_local(int32_t q)
{
    q = q + gb;
    int8_t gb = (int8_t)(q + 1);
    return gb * 3 + q;
}

static int32_t array(int32_t q)
{
    q = q + ga[1];
    int32_t ga[3];
    ga[0] = q;
    ga[1] = q + 1;
    ga[2] = q + 2;
    return ga[0] + ga[1] + ga[2];
}

static int32_t record(int32_t q)
{
    q = q + gs.a + gs.b;
    struct S gs;
    gs.a = q;
    gs.b = 3;
    return gs.a + gs.b;
}

static int32_t static_local(int32_t q)
{
    q = q + gl;
    static int32_t gl = 5;
    gl += q;
    return gl;
}

static int32_t const_local(int32_t q)
{
    q = q + gl;
    const int32_t gl = 11;
    return gl + q;
}

static int32_t writes(int32_t q)
{
    gl = q + 1;
    gl += q;
    gl++;
    int32_t gl = 3;
    return gl;
}

static int32_t address_and_size(int32_t q)
{
    int32_t *p = &gl;
    *p = *p + q;
    q += (int32_t)sizeof(gl);
    int8_t gl = 1;
    return q + gl;
}

static int32_t loops(int32_t q)
{
    int32_t i;
    for (i = 0; i < 3; i++)
        q += gl + i;
    while (gl > 900)
        gl -= 50;
    switch (q & 1) {
    case 0:
        q += gl;
        break;
    default:
        q -= gl;
        break;
    }
    int32_t gl = 7;
    return q + gl;
}

static int32_t in_block(int32_t q)
{
    {
        q += gl;
        gl = q;
    }
    int32_t gl = 2;
    return q + gl;
}

static int32_t nested_block(int32_t q)
{
    {
        q = q + gl;
        int32_t gl = q + 1;
        q = gl;
    }
    return q + gl;
}

static int32_t function_name(int32_t q)
{
    q = fn(q);
    int32_t fn = 4;
    return q + fn;
}

static int32_t declarator_list(int32_t q)
{
    int32_t a = gl, gl = 3;
    return a + gl + q;
}

static int32_t param_hidden(int32_t x)
{
    {
        x = x + 1;
        int32_t x = 100;
        return x;
    }
}

static int32_t declared_first(int32_t q)
{
    int32_t gl = q + 1;
    gl += 2;
    return gl;
}

/* The renamed local and a nested local of the same name stay distinct. */
static int32_t nested_store(int32_t q)
{
    q += (int32_t)sizeof gn;
    int32_t gn = q + 1;
    q += gn;
    {
        int32_t gn;
        gn = 2;
        q += gn;
    }
    q += gn;
    return q;
}

static int32_t nested_twice(int32_t q)
{
    q += gn;
    int32_t gn = q + 1;
    {
        int32_t gn = 2;
        {
            int32_t gn = 3;
            q += gn;
        }
        q += gn;
    }
    return q + gn;
}

static int32_t nested_vla(int32_t n)
{
    int32_t s = n + gn;
    int32_t gn = n + 1;
    int32_t a[gn];
    int32_t i;
    for (i = 0; i < gn; i++)
        a[i] = i;
    {
        int32_t m = n + 2;
        int32_t a[m];
        for (i = 0; i < m; i++)
            a[i] = 10 * i;
        s += a[m - 1];
    }
    for (i = 0; i < gn; i++)
        s += a[i];
    return s;
}

/* No use precedes the later declaration, so no name is the file-scope one. */
static int32_t no_earlier_use(int32_t q)
{
    int32_t z;
    int32_t gp;
    z = 5;
    gp = 3;
    q += gp + z;
    {
        int32_t gp;
        gp = 2;
        q += gp;
    }
    q += gp * 100;
    return q;
}

/* Counters named like int16_t globals that nothing used before: the later
 * locals keep their names, and so the loop counters stay narrowed to a byte. */
static int32_t no_earlier_counters(int32_t q)
{
    int gc0;
    for (gc0 = 0; gc0 < 3; gc0++)
        q = id16((int)q) + 2;
    int gc1;
    for (gc1 = 0; gc1 < 3; gc1++)
        q = id16((int)q) + 2;
    return q;
}

static int32_t long61(int32_t q)
{
    q += vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    int32_t vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = q + 1;
    {
        int32_t vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 7;
        q += vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    }
    return vaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa + q;
}

static int32_t long62(int32_t q)
{
    q += waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    int32_t waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = q + 1;
    {
        int32_t waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 7;
        q += waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    }
    return waaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa + q;
}

static int32_t long63(int32_t q)
{
    q += zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    int32_t zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = q + 1;
    {
        int32_t zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 7;
        q += zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    }
    return zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa + q;
}

/* Only a nested local of a 63-character name: its rename keeps the suffix. */
static int32_t long63_nested(int32_t q)
{
    q += zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    {
        int32_t zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = 7;
        q += zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;
    }
    return zaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa + q;
}

/* Two renamed locals whose names differ only in the last characters. */
static int32_t long_pair(int32_t q)
{
    q += uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1;
    q += uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2;
    int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1 = q + 1;
    int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2 = q + 2;
    {
        int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1 = 5;
        int32_t uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2 = 6;
        q += uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1 * 3;
        q += uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2;
    }
    return uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq1 * 100 +
           uaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq2 + q;
}

static void pr(int32_t v)
{
    printf("%ld\n", (long)v);
}

int main(void)
{
    pr(byte_ptr(109));
    pr(byte_ptr(1));
    pr(scalar(1));
    pr(narrow_local(1));
    pr(array(1));
    pr(record(1));
    pr(static_local(1));
    pr(static_local(1));
    pr(const_local(1));
    pr(writes(5));
    pr(gl);
    pr(address_and_size(4));
    pr(gl);
    pr(loops(7));
    pr(gl);
    pr(in_block(6));
    pr(gl);
    pr(nested_block(1));
    pr(function_name(1));
    pr(declarator_list(1));
    pr(param_hidden(1));
    pr(declared_first(1));
    pr(gl);
    pr(nested_store(1));
    pr(nested_twice(1));
    pr(nested_vla(3));
    pr(no_earlier_use(1));
    pr(no_earlier_counters(1));
    pr(long61(1));
    pr(long62(1));
    pr(long63(1));
    pr(long63_nested(1));
    pr(long_pair(1));
    return 0;
}
