#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
struct B { int8_t *l; int8_t c; };
int main(void) {
  int k = 1;
  if (k) { struct A a = { 3, 70001L }; struct A *pa = &a; struct A **ppa = &pa;
    printf("%ld %d\n", (long)(*ppa)->l, (*ppa)->c); (*ppa)->l += 5; printf("%ld\n", (long)a.l); }
  return 0;
}
