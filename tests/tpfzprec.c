/* size_t conversions with a precision: the 'z' after the precision was
 * printed as a letter and the argument left for the next conversion. */
#include <stdio.h>

int main( void )
{
    size_t n = 42;

    printf( "%.5zu|%d\n", n, 7 );
    printf( "%8.4zx|%s\n", n, "next" );
    printf( "%-7.3zu|%zu|%5zu|%05zu\n", n, n, n, n );
    return 0;
}
