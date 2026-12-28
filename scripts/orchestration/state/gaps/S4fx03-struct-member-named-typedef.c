#include <stdio.h>
#include <stdint.h>
typedef int32_t T;
typedef uint8_t U;
typedef struct { int16_t m; int8_t n; } S;
int32_t gl[4] = {70001L, 70002L, 70003L, 70004L};
int16_t gs[4] = {301, 302, 303, 304};
int16_t w = 300;
int32_t gz = 1000000L;
int16_t fb(int16_t x) { return x + 41; }
void out(int32_t v) { printf("%ld\n", (long)v); }

void f(int k)
{
    int32_t s = 0;
    { struct { int16_t T; T u; } q = {4, 70000L}; s += q.T + q.u; s += (&q)->T; T r = 70001L; s += r; }
    out(s);
}
int main(void) { f(1); return 0; }
