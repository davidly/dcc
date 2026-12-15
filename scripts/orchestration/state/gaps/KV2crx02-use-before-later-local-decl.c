/* KV2crx02: use of an outer-scope name BEFORE a later declaration of the same
 * name in the same block resolves to the later local (reads an uninitialised
 * frame slot). Valid C: the scope of the local 'x' starts after its
 * declarator, so the first 'x' is the global int8_t x.
 *
 * clang (ASan/UBSan/MSan clean):  70 / 10
 * parent 7dcaa282 and bind/KV2 1495bfb9, peep and nopeep: 11 / (stale stack)
 *
 * This is the shared root cause of the three oracle REGRESSION files
 * g1/kc0015 (f5: global a, later 'const int16_t a'), g2/kf0013 (f3: globals
 * j r c t, later locals), g2/kh0055 (f2: global x, later 'int32_t *x'):
 * the parent and the head read the same never-written slots; only the stale
 * stack contents differ with the code layout. Not a KV2 defect.
 */
#include <stdio.h>
#include <stdint.h>

int8_t x = (int8_t)77u;

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }

static uint32_t f2(int32_t q)
{
    uint32_t acc = 11U;
    q = (int32_t)((q > 3) ? (uint32_t)x : (uint32_t)sizeof(x));
    int32_t *x = &q;
    return acc ^ (uint32_t)*x;
}

int main(void)
{
    pr(f2(109));
    pr(f2(1));
    return 0;
}
