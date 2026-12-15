/* T2a: shift forms. A shift's result has the promoted type of its LEFT operand whatever the count's type is.
 * NEST builds a nested-block form and a function-scope twin; every pair must agree, and agree with the host. */
#include <stdio.h>

typedef unsigned short u16;
#ifdef __GNUC__
typedef unsigned int u32;
typedef int s32;
#define L(x) ((unsigned long)(x))
#else
typedef unsigned long u32;
typedef long s32;
#define L(x) (x)
#endif
typedef unsigned char u8;
typedef short s16;
typedef signed char s8;

#define NEST(n, LT, CT, RT, EXPR) \
    RT n##_n(LT a, CT b) { { LT ka = a; CT kb = b; EXPR; } } \
    RT n##_h(LT a, CT b) { LT ka = a; CT kb = b; EXPR; }

#define SHAPES(n, LT, CT) \
    NEST(n##_l, LT, CT, u32, return (u32)(ka << kb)) \
    NEST(n##_r, LT, CT, u32, return (u32)(ka >> kb)) \
    NEST(n##_c, LT, CT, u32, ka <<= kb; return (u32)ka) \
    NEST(n##_d, LT, CT, u32, ka >>= kb; return (u32)ka) \
    NEST(n##_s, LT, CT, u32, return (u32)(unsigned char)((ka << kb) + 1))

SHAPES(u16c8, u16, s8)
SHAPES(u16c16, u16, s16)
SHAPES(u16cu, u16, u16)
SHAPES(u16cl, u16, s32)
SHAPES(u16cul, u16, u32)
SHAPES(u8cl, u8, s32)
SHAPES(s16cl, s16, s32)
SHAPES(s16cul, s16, u32)
SHAPES(s8cl, s8, s32)
SHAPES(u32cl, u32, s32)
SHAPES(s32c8, s32, s8)
SHAPES(s32cu, s32, u16)
SHAPES(s32cul, s32, u32)

s32 cnt[2] = { 3, 5 };
s32 getcnt(s32 v) { return v; }
u32 nest_const(u16 a) { { u16 ka = a; return (u32)(ka << 3L); } }
u32 hoist_const(u16 a) { u16 ka = a; return (u32)(ka << 3L); }
u32 nest_arr(u16 a, int i) { { u16 ka = a; s32 *p = cnt; return (u32)(ka << p[i]); } }
u32 hoist_arr(u16 a, int i) { u16 ka = a; s32 *p = cnt; return (u32)(ka << p[i]); }
u32 nest_call(u16 a, s32 v) { { u16 ka = a; return (u32)(ka << getcnt(v)); } }
u32 hoist_call(u16 a, s32 v) { u16 ka = a; return (u32)(ka << getcnt(v)); }
u32 nest_cmp(u16 a, s32 v) { { u16 ka = a; s32 kb = v; return (u32)((ka << kb) < 100); } }

static int bad;
#define CHK(x, y) do { u32 xx = (u32)(x), yy = (u32)(y); if (xx != yy) { ++bad; printf("MISMATCH %s %lx %lx\n", #x, L(xx), L(yy)); } } while (0)
#define RUN(n, LT, CT, A, B) \
    printf("%s %lx %lx %lx %lx %lx\n", #n, L(n##_l_n((LT)(A), (CT)(B))), L(n##_r_n((LT)(A), (CT)(B))), \
           L(n##_c_n((LT)(A), (CT)(B))), L(n##_d_n((LT)(A), (CT)(B))), L(n##_s_n((LT)(A), (CT)(B)))); \
    CHK(n##_l_n((LT)(A), (CT)(B)), n##_l_h((LT)(A), (CT)(B))); \
    CHK(n##_r_n((LT)(A), (CT)(B)), n##_r_h((LT)(A), (CT)(B))); \
    CHK(n##_c_n((LT)(A), (CT)(B)), n##_c_h((LT)(A), (CT)(B))); \
    CHK(n##_d_n((LT)(A), (CT)(B)), n##_d_h((LT)(A), (CT)(B))); \
    CHK(n##_s_n((LT)(A), (CT)(B)), n##_s_h((LT)(A), (CT)(B)))

int main(void)
{
    RUN(u16c8, u16, s8, 65436U, 3);
    RUN(u16c16, u16, s16, 65436U, 3);
    RUN(u16cu, u16, u16, 65436U, 3);
    RUN(u16cl, u16, s32, 65436U, 3L);
    RUN(u16cul, u16, u32, 65436U, 3UL);
    RUN(u8cl, u8, s32, 200U, 3L);
    RUN(s16cl, s16, s32, -1234, 3L);
    RUN(s16cul, s16, u32, -1234, 3UL);
    RUN(s8cl, s8, s32, -100, 3L);
    RUN(u32cl, u32, s32, 0x80001234UL, 3L);
    RUN(s32c8, s32, s8, 0x12345678L, 3);
    RUN(s32cu, s32, u16, 0x12345678L, 3U);
    RUN(s32cul, s32, u32, 0x12345678L, 3UL);
    printf("const %lx arr %lx call %lx cmp %lx\n", L(nest_const(65436U)), L(nest_arr(65436U, 0)),
           L(nest_call(65436U, 3L)), L(nest_cmp(65436U, 3L)));
    CHK(nest_const(65436U), hoist_const(65436U));
    CHK(nest_arr(65436U, 1), hoist_arr(65436U, 1));
    CHK(nest_call(65436U, 3L), hoist_call(65436U, 3L));
    printf("bad=%d\n", bad);
    return bad != 0;
}
