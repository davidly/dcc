/* BUG-280: a global pointer to rows initialized in braces, through a cast or
 * with the address of a member's row steps by elements. */
#include <stdio.h>
#include <stdint.h>
int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
struct S { int16_t pad; int16_t m[3][2]; } s = { 9, { { 1, 2 }, { 3, 4 }, { 5, 6 } } };
int16_t (*p1)[3] = { a + 1 };
int16_t (*p2)[3] = (int16_t (*)[3])(a + 2);
int16_t (*p3)[2] = &s.m[1];
int16_t (*p4)[3] = a + 3;
int16_t (*p5)[3] = &a[2];

int main(void)
{
    printf("%d %d %d %d %d\n", p1[0][1], p2[0][1], p3[0][1], p4[0][1], p5[1][0]);
    return 0;
}
