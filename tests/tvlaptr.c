/* `*` of a variable-length array of pointers (BUG-397): `*v` reads the first
 * element, also when a fixed array in another block has the same name. */
#include <stdio.h>
#include <stdint.h>

struct S { int16_t a, b; };

char s[6];
int16_t nums[4] = { 10, 20, 30, 40 };
struct S recs[3] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };

int at(const char *p) { return (int)(p - s); }

void chars(int n)
{
    char *v[n];

    v[0] = s + 1;
    v[1] = s + 4;
    printf("%d", at(*v));
    *v += 1;
    printf(" %d", at(v[0]));
    ++*v;
    printf(" %d", at(v[0]));
    (*v)++;
    printf(" %d", at(v[0]));
    printf(" %d", at((*v)--));
    *v -= 2;
    **v = 5;
    *(*v)++ = 6;
    printf(" %d %d %d", at(v[0]), s[1], s[2]);
    printf(" %d %d\n", at(n ? *v : s), *v == v[1] ? 1 : 0);
}

void others(int n)
{
    int16_t *w[n];
    struct S *r[n];
    int16_t **d[n];
    int i;

    for (i = 0; i < n; i++) {
        w[i] = nums + i;
        r[i] = recs + i;
        d[i] = w + i;
    }
    printf("%d %d %d %d", **w, ***d, (*r)->b, (**r).a);
    *w += 2;
    (*r)++;
    **w += 1;
    printf(" %d %d %d %d\n", **w, ***d, (*r)->b, *w[1]);
}

void names(int n)
{
    {
        char *v[2];

        v[0] = s + 1;
        v[1] = s + 2;
        printf("%d %d", at(*v), at(*(v + 1)));
    }
    {
        char *v[n];

        v[0] = s + 3;
        printf(" %d", at(*v));
        {
            char *v[2];

            v[0] = s + 4;
            *v += 1;
            printf(" %d", at(*v));
        }
        *v += 1;
        printf(" %d\n", at(*v));
    }
}

int first(int n, char *v[n])
{
    *v += 1;
    return at(*v);
}

int main(void)
{
    char *v[2];

    v[0] = s + 2;
    chars(2);
    others(3);
    names(2);
    printf("%d\n", first(2, v));
    return 0;
}
