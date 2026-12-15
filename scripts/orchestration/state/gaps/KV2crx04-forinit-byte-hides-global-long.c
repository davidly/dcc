/* KV2crx04: a for-init one-byte local hiding a 4-byte (int32_t) GLOBAL of the same name.
 * The loop never terminates under dcc (the condition/step use the wrong object);
 * the same shape hiding an int16_t or uint8_t global is correct.
 *
 * clang: 6
 * parent 7dcaa282 and bind/KV2 1495bfb9 (peep and nopeep): hangs (ntvcm timeout)
 *
 * Not a KV2 regression (parent and head agree).
 */
#include <stdio.h>
#include <stdint.h>

int32_t gl = 100000L;

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }

static uint32_t b4(void)
{
    uint32_t acc = 0;
    for (uint8_t gl = 1; gl != 4; gl++) {
        acc += gl;
    }
    return acc;
}

int main(void)
{
    pr(b4());
    return 0;
}
