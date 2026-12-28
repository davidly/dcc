/* P6: token-level re-parses: a static-inline function whose first statement
 * is a simple local declaration, and a compound literal in an expression. */
typedef unsigned int uint16_t;

static inline uint16_t g(uint16_t addr)
{
    int t = addr + 1;
    return t;
}

int h(void)
{
    int x;
    x = (int){ 3 } + g(1);
    return x;
}
