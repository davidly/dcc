#include <stdio.h>
typedef float ftype;
int A[20][20];
void filla()
{
    register int i, j;
    for ( i = 0; i < 20; i++ )
        for ( j = 0; j < 20; j++ )
            A[ i ][ j ] = (ftype) ( i + j + 2 );
}
int main(void) { filla(); printf("%d\n", (int)A[3][4]); return 0; }
