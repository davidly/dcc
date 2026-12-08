/* BUG-104: a string initializer longer than a one-dimensional char array is
 * not diagnosed. `char a[2] = "abc";` emits three bytes for a two-byte object
 * at file scope, and the braced and local forms silently truncate. The nested
 * forms (a struct member, a row of a two-dimensional array) are rejected with
 * DCC-E0903.
 *
 * DCC-EXPECT-ERROR: string initializer too long for char array
 */
#include <stdio.h>

char a[2] = "abc";

int main(void)
{
    char b[2] = {"abc"};

    printf("%d %d %d %d\n", a[0], a[1], b[0], b[1]);
    return 0;
}
