#!/usr/bin/env python3
"""genshape.py <outdir> : generate the P2 soundness corpus (oraclesplit --extra <outdir>).

st<S><T>.c : narrow source type S stored into destination type T (all 4 x 6 pairs) through every store form
              (deref, cast, array element, member, local copy, nested-block copy, two stores of one value, register
              pressure, load-store, volatile, conditional source, bool source, bit-field, pre-increment, compound).
sh<X><C>.c : shifted type X, count type C (all 4 x 6 pairs): count as parameter, block-local, array element, compound
              shift through pointer/array/member, byte-sized and word-sized shifted values.
Letters: a int8 b uint8 c int16 d uint16 e int32 f uint32. Printing main, fixed-width types, defined behaviour only."""
import os
import sys

TYPES = {"a": "int8_t", "b": "uint8_t", "c": "int16_t", "d": "uint16_t", "e": "int32_t", "f": "uint32_t"}
VALS = [0, 1, 2, 0x7F, 0x80, 0xFF, 0x100, 0x1234, 0x7FFF, 0x8000, 0xA5A5, 0xFFFF, 0xFFFE, 0x55AA]

ST = r"""#include <stdint.h>
#include <stdio.h>
typedef %(S)s src_t;
typedef %(T)s dst_t;
struct rec { dst_t pad; dst_t m; dst_t post; };
struct bfs { uint16_t pre : 3; uint16_t b : 5; uint16_t c : 7; };
static src_t gsrc[4];
static unsigned long h;
static void mix(unsigned long v) { h = h * 31UL + v; }
static void dump3(const dst_t *p) { mix((unsigned long)(uint32_t)p[0]); mix((unsigned long)(uint32_t)p[1]); mix((unsigned long)(uint32_t)p[2]); }

static void st_deref(dst_t *p, src_t v) { *p = v; }
static void st_cast(dst_t *p, src_t v) { *p = (dst_t)v; }
static void st_arr(dst_t *a, int i, src_t v) { a[i] = v; }
static void st_mem(struct rec *r, src_t v) { r->m = v; }
static void st_local(dst_t *p, src_t v) { src_t w = v; *p = w; }
static void st_blk(dst_t *p, src_t v) { { src_t w = v; *p = w; } }
static void st_blk2(dst_t *p, src_t v) { { dst_t w = (dst_t)v; *p = w; } }
static void st_two(dst_t *p, dst_t *q, src_t v) { *p = v; *q = v; }
static void st_share(dst_t *p, dst_t *q, src_t v) { int32_t w = (int32_t)v; *p = (dst_t)w; *q = (dst_t)w; mix((unsigned long)(uint32_t)w); }
static long st_press(dst_t *p, src_t v, long x, long y)
{
    long z = x * y + (long)v;
    *p = v;
    return z + x + y + (long)(uint32_t)*p;
}
static void st_load(dst_t *p, src_t *q) { *p = *q; }
static void st_vol(volatile dst_t *p, src_t v) { *p = v; }
static void st_cond(dst_t *p, src_t v, int k) { *p = k ? v : (src_t)3; }
static void st_bool(dst_t *p, src_t v) { _Bool b = v != 0; *p = b; }
static void st_bf(struct bfs *r, src_t v) { r->b = v; r->c = v; }
static void st_inc(dst_t *p, src_t v) { (*p)++; *p = v; }
static void st_cmp(dst_t *p, src_t v, src_t w) { *p = v; if (*p == (dst_t)w) mix(7UL); }
static void st_add(dst_t *p, src_t v, src_t w) { *p = v; *p += w; }
static void st_ret(dst_t *p, src_t v) { *p = v; mix((unsigned long)(uint32_t)(dst_t)(*p + 1)); }
static void st_glob(src_t v) { static dst_t g; g = v; mix((unsigned long)(uint32_t)g); }

int main(void)
{
    int i, j;
    static dst_t buf[8];
    static struct rec rc[2];
    static struct bfs bf;
    src_t loaded;

    for (i = 0; i < %(NV)d; i++) {
        static const unsigned vals[%(NV)d] = { %(VALS)s };
        src_t v = (src_t)vals[i];
        src_t w = (src_t)vals[(i + 3) %% %(NV)d];

        for (j = 0; j < 8; j++) buf[j] = (dst_t)0x5a;
        st_deref(&buf[1], v); dump3(buf);
        st_cast(&buf[2], v); dump3(buf);
        st_arr(buf, 3, v); dump3(buf + 2);
        for (j = 0; j < 2; j++) { rc[j].pad = (dst_t)9; rc[j].m = (dst_t)8; rc[j].post = (dst_t)7; }
        st_mem(&rc[1], v); dump3(&rc[1].pad);
        st_local(&buf[4], v); dump3(buf + 3);
        st_blk(&buf[5], v); dump3(buf + 4);
        st_blk2(&buf[6], v); dump3(buf + 5);
        st_two(&buf[1], &buf[7], v); dump3(buf);
        st_share(&buf[2], &buf[6], v); dump3(buf + 1);
        mix((unsigned long)st_press(&buf[2], v, 3L, (long)i + 5L)); dump3(buf + 1);
        gsrc[1] = v; loaded = gsrc[1];
        st_load(&buf[3], &loaded); dump3(buf + 2);
        st_vol(&buf[4], v); dump3(buf + 3);
        st_cond(&buf[5], v, i & 1); dump3(buf + 4);
        st_bool(&buf[6], v); dump3(buf + 5);
        bf.pre = 5; bf.b = 0; bf.c = 0;
        st_bf(&bf, v); mix((unsigned long)bf.pre); mix((unsigned long)bf.b); mix((unsigned long)bf.c);
        st_inc(&buf[7], v); dump3(buf + 5);
        st_cmp(&buf[1], v, w); dump3(buf);
        st_add(&buf[2], v, w); dump3(buf + 1);
        st_ret(&buf[3], v); dump3(buf + 2);
        st_glob(v);
    }
    printf("%%s %%08lx\n", "%(NAME)s", h & 0xffffffffUL);
    return 0;
}
"""

SH = r"""#include <stdint.h>
#include <stdio.h>
typedef %(X)s val_t;
typedef %(C)s cnt_t;
struct rec { val_t pad; val_t m; val_t post; };
static unsigned long h;
static void mix(unsigned long v) { h = h * 31UL + v; }
static const int counts[10] = { 0, 1, 2, 3, 5, 7, 8, 9, 12, 15 };
%(SHAPES)s
int main(void)
{
    int i, j;
    static const unsigned vals[10] = { 0u, 1u, 0x7fu, 0x80u, 0xffu, 0x1234u, 0x7fffu, 0x8000u, 0xa5a5u, 0xffffu };
    cnt_t cs[2];

    for (i = 0; i < 10; i++)
        for (j = 0; j < 10; j++) {
            val_t v = (val_t)vals[i];
            int n = counts[j];
            struct rec r;
            val_t a[3];
            cnt_t c = (cnt_t)n;

            cs[0] = (cnt_t)n; cs[1] = (cnt_t)(n ^ 1);
            r.pad = (val_t)1; r.m = v; r.post = (val_t)2;
            a[0] = (val_t)3; a[1] = v; a[2] = (val_t)4;
            mix((unsigned long)(uint32_t)f_param(v, c));
            mix((unsigned long)(uint32_t)f_block(v, n));
            mix((unsigned long)(uint32_t)f_elem(v, cs));
            mix((unsigned long)(uint32_t)f_ret(v, c));
            f_cmp_store(&a[1], v, c); mix((unsigned long)(uint32_t)a[0]); mix((unsigned long)(uint32_t)a[1]); mix((unsigned long)(uint32_t)a[2]);
            f_comp_ptr(&r.m, c); mix((unsigned long)(uint32_t)r.pad); mix((unsigned long)(uint32_t)r.m); mix((unsigned long)(uint32_t)r.post);
            f_comp_blk(&a[1], n); mix((unsigned long)(uint32_t)a[0]); mix((unsigned long)(uint32_t)a[1]); mix((unsigned long)(uint32_t)a[2]);
            mix((unsigned long)(uint32_t)f_press(v, c, 3L, (long)i + 5L));
            mix((unsigned long)(uint32_t)f_cond(v, c, i & 1));
        }
    printf("%%s %%08lx\n", "%(NAME)s", h & 0xffffffffUL);
    return 0;
}
"""

SHAPES_L = r"""
static val_t f_param(val_t v, cnt_t c) { return (val_t)(v %(OP)s c); }
static val_t f_block(val_t v, int n) { val_t r; { cnt_t c = (cnt_t)n; r = (val_t)(v %(OP)s c); } return r; }
static val_t f_elem(val_t v, const cnt_t *cs) { return (val_t)(v %(OP)s cs[0]); }
static val_t f_ret(val_t v, cnt_t c) { val_t r = (val_t)(v %(OP)s c); return (val_t)(r + 1); }
static void f_cmp_store(val_t *p, val_t v, cnt_t c) { *p = (val_t)(v %(OP)s c); if (*p == v) mix(3UL); }
static void f_comp_ptr(val_t *p, cnt_t c) { *p %(OP)s= c; }
static void f_comp_blk(val_t *p, int n) { { cnt_t c = (cnt_t)n; *p %(OP)s= c; } }
static long f_press(val_t v, cnt_t c, long x, long y) { long z = x * y; val_t r = (val_t)(v %(OP)s c); return z + x + (long)(uint32_t)r + y; }
static val_t f_cond(val_t v, cnt_t c, int k) { return k ? (val_t)(v %(OP)s c) : (val_t)(v %(OP2)s c); }
"""


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    count = 0
    for s in "abcd":
        for t in "abcdef":
            name = "st" + s + t
            vals = [v for v in VALS if s in "cd" or v <= 0xFF]
            text = ST % {"S": TYPES[s], "T": TYPES[t], "NAME": name, "NV": len(vals),
                         "VALS": ", ".join("0x%xu" % v for v in vals)}
            open(os.path.join(out, name + ".c"), "w").write(text)
            count += 1
    for x in "abcd":
        for c in "abcdef":
            name = "sh" + x + c
            # left shifts only on unsigned shifted types (signed left shift of a negative is undefined)
            ops = [(">>", ">>")] + ([("<<", "<<")] if x in "bd" else [])
            for k, (op, op2) in enumerate(ops):
                nm = name if k == 0 else name + "l"
                shapes = SHAPES_L % {"OP": op, "OP2": op2}
                text = SH % {"X": TYPES[x], "C": TYPES[c], "NAME": nm, "SHAPES": shapes}
                open(os.path.join(out, nm + ".c"), "w").write(text)
                count += 1
    print("generated", count, "files in", out)


main()
