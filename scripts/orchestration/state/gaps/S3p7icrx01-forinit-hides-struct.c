/* Parent bug (S3p7g-base 0d77ec67 and S3p7i c3489e10 alike, found by the S3p7i cr generator: 73 of 1000 programs):
 * a for-init local that hides a global STRUCT of the same name, with the global's member read after the loop, is valid C
 * but dcc stops with "fatal: MIR emission is required". clang prints 8. */
#include <stdint.h>
#include <stdio.h>
struct R { int16_t b; uint32_t c; };
struct R gs = { 1, 2 };
int32_t f(uint8_t a)
{
    int32_t t = a;
    for (uint16_t gs = 0; gs < 3; gs++) { t += gs; }
    return t + gs.b;
}
int main(void)
{
    printf("%ld\n", (long)f(4));
    return 0;
}
