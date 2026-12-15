#include <stdio.h>
typedef float ftype;
ftype A[20][20];
static void fillar()
{
    register int i; register int j;
    for ( i = 0; i < 20; i++ )
        for ( j = 0; j < 20; j++ )
            A[ i ][ j ] = ( (ftype) ( i + j + 2 ) ) / 3.0;
}
int main(void) { fillar(); printf("%d\n", (int)A[3][4]); return 0; }
