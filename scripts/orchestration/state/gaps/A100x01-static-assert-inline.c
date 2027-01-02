/* Valid C11, refused: a _Static_assert that starts the body of a static inline
 * function gives DCC-E0531 "type expected near '_Static_assert'". */
#include <stdio.h>
static inline int f(int x) { _Static_assert(sizeof(int) >= 2, "int"); return x + 1; }
int main(void) { printf("%d\n", f(1)); return 0; }
