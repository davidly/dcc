#include <stdio.h>
#include <stdint.h>
struct P1 { int16_t a; };
struct P2 { int16_t a, b; };
struct W { struct P2 p[2][2]; int16_t k; };
struct P1 gA[2][2][2] = { {5, {6}, {{9}}} };
struct P1 gB[3][3] = {1, {2}, 3, {{4}}, {{5}, 6, {7}}};
struct P1 gC[2][2] = {1, {.a=2}, 3, {4}};
struct W gw = { {1,2,{3,4},{5,6}}, 7 };
static void d(const char *n, const void *p, int c)
{
    const int16_t *q = p; int i;
    printf("%s:", n);
    for (i = 0; i < c; ++i) printf(" %d", (int)q[i]);
    printf("\n");
}
int main(void)
{
    static struct P1 sA[2][2][2] = { {5, {6}, {{9}}} };
    static struct P1 sB[3][3] = {1, {2}, 3, {{4}}, {{5}, 6, {7}}};
    struct W lw = { {1,2,{3,4},{5,6}}, 7 };
    int16_t i3[2][2][2] = { 1, {2}, {{3}}, 4 };
    int16_t i3b[2][2][2] = { {1, {2}}, {3, {4}} };
    d("gA", gA, 8); d("gB", gB, 9); d("gC", gC, 4); d("gw", &gw, 9);
    d("sA", sA, 8); d("sB", sB, 9); d("lw", &lw, 9); d("i3", i3, 8); d("i3b", i3b, 8);
    return 0;
}
