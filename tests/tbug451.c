/* BUG-451: `T a[];` does not take away the length that an earlier declaration
 * of the array gave. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t A[];
struct S { int8_t c; int16_t v; };
typedef struct S T[];

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

int16_t g[3] = { 1, 2, 3 };
extern int16_t g[];
int16_t m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
extern int16_t m[][3];
A o = { 4, 5, 6, 7 };
T s = { { 1, 2 }, { 3, 4 } };
extern int16_t *later[];
extern int16_t *later[2];
extern int16_t *later[];
int16_t *later[2] = { g, o };
extern int16_t opened[];
int16_t room[5];
int16_t room[];
int16_t next = 7;
int16_t part[4];
int16_t part[] = { 1, 2 };
char text[6];
char text[] = "ab";
char word[] = "hello";
extern char word[];
int16_t last = 9;

static int local(void)
{
    extern int16_t g[], m[][3];
    extern A o;
    extern T s;
    int16_t i, sum = 0;

    for (i = 0; i < N(o); ++i)
        sum += o[i];
    printf("%d %d %d %d %d\n", N(g), N(m), N(o), N(s), N(m[1]));
    return sum + s[N(s) - 1].v + opened[1];
}

int main(void)
{
    int sum = local();

    printf("%d %d %d %d %d\n", N(g), N(m), N(o), N(s), N(later));
    room[4] = part[3] + 5;
    text[5] = 'x';
    printf("%d %d %d %d\n", N(room), N(part), (int)sizeof text, room[4]);
    printf("%d %d %d %s\n", next, part[1], last, text);
    printf("%d %d %d\n", sum, later[1][2], (int)sizeof word);
    return 0;
}

int16_t opened[2] = { 10, 20 };
