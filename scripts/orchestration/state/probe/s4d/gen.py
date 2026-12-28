"""Generate valid programs whose nested-block locals have every storage/pointer shape, used in
subscript, member, ?:, comparison, division, bool, logical and reversed-subscript contexts."""
import itertools, random, sys
out, n = sys.argv[1], int(sys.argv[2]); R = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 7)
T = ['int8_t','uint8_t','int','unsigned','int32_t','uint32_t','float','_Bool']
PRE = '''#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; uint32_t u; int i; float f; unsigned b:5; int32_t v[3]; int w[2][3]; };
struct B { int i; struct A in; struct A *p; struct A arr[2]; int32_t *lp; int *ip; int32_t *rows[2]; };
int32_t x = 5; int y = 6; struct A z; int w[3] = {1,2,3};
static void show(int32_t v) { printf("%ld ", (long)v); }
'''
def setup(ind):
    return ['struct A a = {1,70000L,80000UL,300,2.5f,9,{70001L,70002L,70003L},{{1,2,3},{4,5,6}}};',
            'struct B b; struct A av[12]; struct A *pa = av; struct B *pb = &b; struct A **ppa = &pa; struct B **ppb = &pb;',
            'int32_t la[64] = {90001L,90002L,90003L}; int ia[64] = {11,12,13}; int8_t ca[3] = {-1,2,-3};',
            'int32_t *lp = la; int *ip = ia; int8_t *cp = ca; int32_t **lpp = &lp; int *ips[2]; int32_t *lps[2];',
            'for (int zi = 0; zi < 12; zi++) av[zi] = a; ips[0] = ia; ips[1] = ia; lps[0] = la; lps[1] = la; b.i = 2; b.in = a; b.p = &a; b.arr[0] = a; b.arr[1] = a; b.lp = la; b.ip = ia; b.rows[0] = la; b.rows[1] = la;',
            '(void)ppb; (void)lpp; (void)cp; (void)ip; (void)ppa;']
base = ['a','(*pa)','pb->in','(*pb->p)','b.arr[k]','pb->arr[k]','(**ppa)','(*(*ppb)->p)','(*ppb)->arr[k]']
def rv(d=0):
    q = R.choice(base)
    leaves = [q+'.l',q+'.u',q+'.i',q+'.c',q+'.b',q+'.v[k]',q+'.w[k][j]','(k+0)['+q+'.v]','lp[k]','k[lp]','(k&1)[ia]','la[j]','lps[k][j]','ips[k][j]','(*lpp)[k]','lpp[0][j]','pb->lp[k]','(*ppb)->ip[j]','pb->rows[k][j]','(*(lps+k))[j]','*(lp+k)','*lps[k]','cp[k]','*(pb->lp + k)','(pa + k)->l','(*ppa + k)->v[j]','(b.arr + k)->l','(pb->arr + k)->w[k][j]','*(*lpp + k)','*(pb->rows[k] + j)','(*(pb->p->v + k))','*++lp','*(ip += k)','(++pa - 1)->l','(pb->p + k)->u','((struct A *)pb->p)->l','(k ? pa : pb->p)->l','*(k ? lp : pb->lp)','pb->p->v[k + 1]','k','j','(int32_t)k']
    if d > 1 or R.random() < .4: return R.choice(leaves)
    a, c = rv(d+1), rv(d+1); m = R.randrange(9)
    return ['(%s + %s)','(%s - %s)','(%s & %s)','(%s ^ %s)','(k ? %s : %s)','(j > 1 ? %s : %s)','(%s && %s)','(%s | %s)','((%s) / ((%s) | 1))'][m] % (a, c)
def lv():
    q = R.choice(base)
    return R.choice([q+'.l',q+'.i',q+'.c',q+'.v[k]',q+'.w[k][j]','lp[k]','(k&1)[lp]','(k*1)[ia]','(k|0)[la]','lps[k][j]','ips[k][j]','pb->rows[k][j]','(*lpp)[k]','cp[k]'])
def stmt():
    m = R.randrange(13)
    if m == 9: return 'printf("%%ld %%d\\n", (long)(%s), (int)(%s));' % (rv(), rv())
    if m == 10: return 'show((%s) != 0); show(%s);' % (R.choice(['pa + k','pb->lp + j','*lpp + k','pb->rows[k]','&pb->arr[k]']), rv(2))
    if m == 11: return 'printf("x", %s, %s, %s);' % (rv(), rv(), rv())
    if m == 12: return '{ int32_t *q; struct A *r; q = pb->lp + k; show(*(q + 1)); show(q[j]); r = pb->arr + k; show(r->v[j]); show((r - pb->arr) + (q - la)); r = *ppa; r->v[k] += %s; (*ppa)->l++; ++pb->p->i; show((r + 0)->l--); *(q + k) = %s; }' % (rv(), rv())
    if m == 0: return 'show(%s);' % rv()
    if m == 1: return '{ _Bool t = %s; show(t); t = %s; show(t); }' % (rv(), rv())
    if m == 2: return '{ int32_t t = %s; uint32_t u; u = (%s) ; show(t); show((int32_t)(u %% 10007UL)); }' % (rv(), rv())
    if m == 3: return 'if (%s %s %s) show(1); else show(2);' % (rv(), R.choice(['<','>','<=','>=','==','!=']), rv())
    if m == 4: return '%s = (%s) & 63; show(%s);' % (lv(), rv(), rv())
    if m == 5: return '{ float t; t = %s; show((int32_t)t & ~255L); t = (%s) && (%s); show((int32_t)t); }' % (rv(2), rv(), rv())
    if m == 6: return '{ int32_t t; t = (%s) || (%s); show(t); t = !(%s); show(t); }' % (rv(), rv(), rv())
    if m == 7: return 'for (int32_t x = 1; x < 4; x++) { char *y = "abcd"; show(x + y[x]); { int32_t *x = lp; show(x[1] + k[x]); } }'
    return '{ struct A { int8_t q; struct A *l; int32_t c; } s; struct A *pa = &s; s.q = 3; s.l = &s; s.c = 70009L; show(pa->l->c); show(pa->c > 65536L ? pa->l->c / 3 : pa->q); }'
for i in range(n):
    body = '\n  '.join(stmt() for _ in range(int(sys.argv[4]) if len(sys.argv) > 4 else 7))
    open('%s/g%05d.c' % (out, i), 'w').write(PRE + 'static void t(int k, int j) {\n if (k < 2) {\n  %s\n  %s\n }\n}\nint main(void) { t(0, 2); t(1, 0); t(1, 1); printf("%%ld %%d\\n", (long)x, y); return 0; }\n' % ('\n  '.join(setup(1)), body))
