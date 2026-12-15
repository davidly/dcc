#include <stdint.h>
int main(void){ int16_t (*pick(register int16_t))(int16_t), z = 3; int16_t *p = &z; *p = 4; return z - 4; }
