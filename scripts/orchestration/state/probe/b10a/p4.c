#include <stdio.h>
#include <stdint.h>

char gm[2][4] = {"ab", {"cd"}};
char gm2[][4] = {{"ab"}, "cd", {"ef"}};
char gc[3] = {"a", };
static char gs[8] = {"he" "llo"};

int main(void)
{
    char lm[2][4] = {{"ab"}, "cd"};
    char lm2[][4] = {{"ab"}, "cd", {"ef"}};
    char (*cm)[4] = (char[2][4]){{"xy"}, {"zw"}};
    int i;
    printf("%s %s %s %s %s %d\n", gm[0], gm[1], gm2[0], gm2[2], gs, (int)sizeof(gm2));
    printf("%s %s %s %s %d\n", lm[0], lm[1], lm2[1], cm[1], (int)sizeof(lm2));
    for (i = 0; i < 3; i++) printf("%d ", gc[i]);
    printf("\n");
    return 0;
}
