/* BUG-389: `?:` as the last argument of a call that takes its arguments in
 * registers, in a function of 50 to 96 blocks: each arm pushed the value. */
#include <stdio.h>
#include <string.h>

int g = 2, x, n;
char buf[8];
char *gs = "glob";

static int copy(int k, char *s, int *p, int *q)
{
    if (g && g && g) strcpy(buf + k, (g || g || g ? s : gs));
    x = ((g || g || g)) & 3;
    return (x ? (x ? (x ? 1 : 1) : 2) : 3);
}

static int compare(int k, char *s, int *p, int *q)
{
    if (g && g && g) n = strcmp(buf + k, (g || g || g ? s : gs));
    x = ((g || g || g)) & 3;
    return (x ? (x ? (x ? 1 : 1) : 2) : 3);
}

static int length(int k, char *s, int *p, int *q)
{
    if (g && g && g) n = (int)strlen((g || g || g ? s : gs));
    x = ((g || g || g)) & 3;
    return (x ? (x ? (x ? 1 : 1) : 2) : 3);
}

static int find(int k, char *s, int *p, int *q)
{
    char *at = buf;

    if (g && g && g) at = strstr(buf + k, (g || g || g ? s : gs));
    x = ((g || g || g)) & 3;
    n = at != 0;
    return (x ? (x ? (x ? 1 : 1) : 2) : 3);
}

static int print(int k, char *s, int *p, int *q)
{
    if (g && g && g) printf("%d %s\n", k, (g || g || g ? s : gs));
    x = ((g || g || g)) & 3;
    return (x ? (x ? (x ? 1 : 1) : 2) : 3);
}

int main(void)
{
    printf("%d", copy(0, "ab", &x, &x));
    printf(" %s\n", buf);
    printf("%d", compare(0, "ab", &x, &x));
    printf(" %d\n", n == 0);
    printf("%d", length(0, "abc", &x, &x));
    printf(" %d\n", n);
    printf("%d", find(0, "b", &x, &x));
    printf(" %d\n", n);
    printf("%d\n", print(4, "cd", &x, &x));
    return 0;
}
