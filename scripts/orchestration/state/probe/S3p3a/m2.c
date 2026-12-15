#include <stdio.h>

#define MK(n) struct { int n##_a; char n##_b; } v_##n

int f(int k)
{
    MK(p);
    MK(q);
    v_p.p_a = k;
    v_p.p_b = 3;
    v_q.q_a = k * 2;
    v_q.q_b = 4;
    return v_p.p_a + v_q.q_a + v_p.p_b + v_q.q_b;
}

int main(void)
{
    printf("%d\n", f(7));
    return 0;
}
