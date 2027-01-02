/* BUG-437: a compound literal whose type name is a grouped declarator. */
#include <stdio.h>
char a[7], b[7], c[7];
int main(void) {
  int g1 = 11, g2 = 12;
  char (**p)[7] = (char (*[3])[7]){ &a, &b, &c };
  int g3 = 13;
  b[2] = 5; c[3] = 9;
  printf("%d %d %d %d %d %d\n", (*p[1])[2], (*p[2])[3], p[0] == &a, g1, g2, g3);
  return 0;
}
