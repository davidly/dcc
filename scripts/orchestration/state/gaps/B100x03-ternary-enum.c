#include <stdio.h>
int main(void){ enum {fa=39} v=fa; enum {b=1}; { printf("%d\n", (int)~b > *&v ? fa : 54); } return 0; }
