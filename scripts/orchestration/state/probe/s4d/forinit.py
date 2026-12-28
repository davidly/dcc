"""Every outer-object kind hidden by a for-init variable of every scalar type; prints clang-comparable output."""
import itertools, os, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
O = ['struct S z;', 'int8_t z[4] = {1,2,3,4};', 'float z;', 'int32_t *z;', 'int32_t z[2][3];', 'uint8_t z;', 'int32_t z = 9;', 'volatile int16_t z;', 'static uint16_t z = 3;', 'int32_t z(int a) { return a; }']
T = ['int16_t', 'uint8_t', 'int32_t', 'uint16_t', 'int8_t', 'uint32_t']
B = ['s += z;', 's += z * 2; if (z == 1) continue; s += a[z];', '{ int32_t t = z + 70000L; s += t; }', 's += (z > 1 ? z : -z); { int8_t *z = a; s += z[1]; } s += z;']
n = 0
for o, t, (bi, b), w in itertools.product(O, T, enumerate(B), (0, 1)):
    st = ['z++', '++z', 'z += 1', 'z = z + 1'][(n + bi) % 4]
    loop = 'for (%s z = 0; z < 4; %s) { %s }' % (t, st, b)
    if w: loop = 'if (k) { %s }' % loop
    open('%s/f%04d.c' % (out, n), 'w').write('#include <stdio.h>\n#include <stdint.h>\nstruct S { int16_t in; int16_t r[2]; };\nint8_t a[4] = {5,6,7,8};\n%s\nint32_t f(int k) { int32_t s = 0; %s return s; }\nint main(void) { printf("%%ld\\n", (long)f(1)); return 0; }\n' % (o, loop)); n += 1
print(n)
