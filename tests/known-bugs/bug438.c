/* BUG-438: an enumeration defined in a sizeof operand outside nested blocks. */
#include <stdio.h>
int main(void) { printf("%d\n", (int)sizeof(enum { A1, B1 }) == (int)sizeof(int)); return 0; }
