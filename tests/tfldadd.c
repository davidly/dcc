/* tfldadd: a 16 -> 32-bit widening that is the right operand of a 32-bit add and
 * sits directly after the computed left operand (a product, a shift, a call
 * result or an earlier add) is folded into the add, which then widens the
 * 16-bit operand by that operand's own type.  The fold is only adopted when the
 * folded stream is no slower on any path and no larger.  Every shape runs at
 * function scope (fs_) and in a nested block (bs_) over wrapping unsigned values
 * (65535) and negative signed values (-1, -32768), so a wrong zero or sign
 * extension changes the printed hash.  The shapes that must keep their
 * conversion (a left operand with two uses, a byte right operand) follow.  Each
 * function runs 8 input pairs; the scope twins must agree. */
#include <stdint.h>
#include <stdio.h>

#define TWIN(NAME, RET, PARAMS, DECL, EXPR) \
static RET fs_##NAME PARAMS { DECL return EXPR; } \
static RET bs_##NAME PARAMS { { DECL return EXPR; } }

#define RUN(NAME, T1, TAB1, T2, TAB2) \
    do { \
        uint32_t ha = 1, hb = 1; \
        int i; \
        for (i = 0; i < 8; ++i) { \
            ha = ha * 31UL + (uint32_t)fs_##NAME((T1)TAB1[i], (T2)TAB2[(i + 3) & 7]); \
            hb = hb * 31UL + (uint32_t)bs_##NAME((T1)TAB1[i], (T2)TAB2[(i + 3) & 7]); \
        } \
        report(#NAME, ha, hb); \
    } while (0)

static const uint16_t tw16[8] = { 0, 1, 255, 256, 1000, 40000, 65534, 65535 };
static const int16_t ts16[8] = { 0, -1, 1, -32768, 32767, -255, 300, -12345 };
static const uint8_t tb8[8] = { 0, 1, 2, 127, 128, 200, 254, 255 };

static uint16_t u16s[4] = { 65535, 40000, 1, 0 };
static int16_t s16s[4] = { -1, -32768, 32767, 300 };
static int16_t sk = -300;

struct pair { uint16_t lo; int16_t hi; };

static uint32_t scale(uint16_t x)
{
    return (uint32_t)x * 77UL + 5UL;
}

static int32_t sscale(int16_t x)
{
    return (int32_t)x * 3 - 7;
}

static void report(const char *name, uint32_t a, uint32_t b)
{
    printf("%s %lu %lu%s\n", name, (unsigned long)a, (unsigned long)b,
           a == b ? "" : " MISMATCH");
}

/* the tgenedge `divide` shape: a product plus a zero-extended remainder */
TWIN(mul_u16, uint32_t, (uint16_t qa, uint16_t ra),
     uint16_t q = qa; uint16_t r = ra;, (uint32_t)q * 1000UL + (uint32_t)r)
/* the pint shape: a negative int added to a long product (sign extension) */
TWIN(mul_s16, int32_t, (int16_t aa, int16_t ca),
     int16_t a = aa; int16_t c = ca;, (int32_t)a * (int32_t)a + (int32_t)c)
TWIN(mul_sk, int32_t, (int16_t aa, int16_t ca),
     int16_t a = aa; int16_t c = ca;, (int32_t)a * sk + (int32_t)c)
/* a negative int widened into an unsigned long: 0xFFFFFFFF + ... */
TWIN(mul_sx, uint32_t, (uint16_t qa, int16_t ca),
     uint16_t q = qa; int16_t c = ca;, (uint32_t)q * (uint32_t)q + (uint32_t)c)
/* the left operand is a shift */
TWIN(shl_u16, uint32_t, (uint16_t qa, uint16_t ra),
     uint16_t q = qa; uint16_t r = ra;, ((uint32_t)q << 3) + (uint32_t)r)
/* the left operand is a call result */
TWIN(call_u16, uint32_t, (uint16_t xa, uint16_t ra),
     uint16_t x = xa; uint16_t r = ra;, scale(x) + (uint32_t)r)
TWIN(call_s16, int32_t, (int16_t xa, int16_t ca),
     int16_t x = xa; int16_t c = ca;, sscale(x) + (int32_t)c)
/* the left operand is itself an add with a widened right operand */
TWIN(chain, uint32_t, (uint16_t ba, uint16_t ca),
     uint16_t b = ba; uint16_t c = ca; uint32_t a = 70000UL;,
     a + (uint32_t)b + (uint32_t)c)
/* the right operand is an array element or a member load */
TWIN(elem_u16, uint32_t, (uint16_t qa, uint16_t ia),
     uint16_t q = qa; uint16_t i = ia;,
     (uint32_t)q * 1000UL + (uint32_t)u16s[i & 3])
TWIN(elem_s16, int32_t, (int16_t aa, int16_t ia),
     int16_t a = aa; int16_t i = ia;,
     (int32_t)a * 100 + (int32_t)s16s[i & 3])
TWIN(member, uint32_t, (uint16_t qa, uint16_t la),
     uint16_t q = qa; struct pair l; struct pair *p = &l; l.lo = la; l.hi = -2;,
     (uint32_t)q * 1000UL + (uint32_t)p->lo)
TWIN(member_s, int32_t, (int16_t aa, int16_t ha),
     int16_t a = aa; struct pair l; struct pair *p = &l; l.lo = 65535; l.hi = ha;,
     (int32_t)a * 100 + (int32_t)p->hi)
/* no fold: the left operand has a second use */
TWIN(two_uses, uint32_t, (uint16_t qa, uint16_t ra),
     uint16_t q = qa; uint16_t r = ra; uint32_t t = (uint32_t)q * 1000UL;,
     (t + (uint32_t)r) ^ t)
/* no fold: a byte right operand is not a 16-bit widening */
TWIN(byte_r, uint32_t, (uint16_t qa, uint8_t ra),
     uint16_t q = qa; uint8_t r = ra;, (uint32_t)q * 1000UL + (uint32_t)r)

int main(void)
{
    RUN(mul_u16, uint16_t, tw16, uint16_t, tw16);
    RUN(mul_s16, int16_t, ts16, int16_t, ts16);
    RUN(mul_sk, int16_t, ts16, int16_t, ts16);
    RUN(mul_sx, uint16_t, tw16, int16_t, ts16);
    RUN(shl_u16, uint16_t, tw16, uint16_t, tw16);
    RUN(call_u16, uint16_t, tw16, uint16_t, tw16);
    RUN(call_s16, int16_t, ts16, int16_t, ts16);
    RUN(chain, uint16_t, tw16, uint16_t, tw16);
    RUN(elem_u16, uint16_t, tw16, uint16_t, tw16);
    RUN(elem_s16, int16_t, ts16, int16_t, ts16);
    RUN(member, uint16_t, tw16, uint16_t, tw16);
    RUN(member_s, int16_t, ts16, int16_t, ts16);
    RUN(two_uses, uint16_t, tw16, uint16_t, tw16);
    RUN(byte_r, uint16_t, tw16, uint8_t, tb8);
    return 0;
}
