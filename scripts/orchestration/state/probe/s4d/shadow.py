"""Every outer-object kind shadowed in a nested block by every inner kind and element type."""
import itertools, os, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
O = ['int32_t x = 5;','int8_t x[4] = {1,2,3,4};','float *x;','struct S x;','int32_t x[2][3];','char *x[2];','static uint8_t x[9];','PARAM','LOCAL','FORINIT']
T = ['int8_t','uint8_t','int16_t','uint32_t','float','_Bool','struct S','int8_t *']
I = {'vla':'%s x[n];','vla2':'%s x[n][3];','vlarow':'%s q[n][3]; %s (*x)[3] = q;','vlap':'%s q[n][n]; %s (*x)[n] = q;','ptr':'%s q[4]; %s *x = q;','pp':'%s q[4]; %s *r = q; %s **x = &r;','arr':'%s x[4];','arr2':'%s x[4][3];','row':'%s q[4][3]; %s (*x)[3] = q;','stat':'static %s x[4];','aptr':'%s q[4]; %s *x[2]; x[0] = q; x[1] = q;'}
n = 0
for (oi, o), (t, (k, d)) in itertools.product(enumerate(O), itertools.product(T, I.items())):
    two = k in ('vla2','vlarow','vlap','arr2','row','aptr'); pp = k == 'pp'
    e = '(*x)[i]' if pp else 'x[1][i]' if two else 'x[i]'
    r = '(int32_t)' + {'struct S': e+'.b', 'int8_t *': '*'+e}.get(t, e)
    setv = {'struct S': 'b.a = 1; b.b = 300; b.c = 70001L; %s = b; %s.b++; ' % (e, e), 'int8_t *': '%s = &g; ' % e}.get(t, '%s = 3; %s += 2; ' % (e, e))
    ex = {'struct S': e+'.c', 'int8_t *': '(int32_t)*'+e}.get(t, e)
    more = 'sum += %s; sum += (i ? %s : %s) > 2; if (%s != 1) sum++; { int32_t l; float f; _Bool z; l = %s; f = %s; z = %s; sum += l + (int32_t)f + z; } printf("%%d ", (int)%s); ' % (r, ex, ex, ex, ex, ex, ex, ex)
    if t not in ('struct S','int8_t *'): more += '{ int32_t l; l = -%s; sum += l; sum += %s + 1; %s++; sum += i%s; } ' % (e, e, e, '[x]' if not (two or pp) else '')
    init = 'int i; for (i = 0; i < 2; i++) { ' + setv + more + '}'
    dt = t if not t.endswith('*') else 'P8'
    decl = d.replace('%s', dt)
    body = '{ %s %s }' % (decl, init)
    glob = o if oi < 7 else ''
    par, pre, arg = '', '', ''
    if oi == 7: par, arg = ', int32_t x', ', 5'; body = 'sum = x; if (n) ' + body
    if oi == 8: pre = 'int32_t x = 4; sum = x; '; body = 'if (n) ' + body + ' sum += x;'
    if oi == 9: body = 'for (int32_t x = 1; x < 2; x++) { sum += x; %s }' % body
    open('%s/s%05d.c' % (out, n), 'w').write('#include <stdio.h>\n#include <stdint.h>\nstruct S { int8_t a; int b; int32_t c; }; typedef int8_t *P8; int8_t g = 7;\n%s\nint32_t f(int n%s) { int32_t sum = 0; struct S b; b.a = 0; (void)b; %s%s return sum; }\nint main(void) { printf("%%ld\\n", (long)f(4%s)); return 0; }\n' % (glob, par, pre, body, arg)); n += 1
print(n)
