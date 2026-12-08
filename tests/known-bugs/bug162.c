/* BUG-162: an omitted-extent file-scope array whose designators make it larger
 * than the 16-bit address space is not diagnosed (about 100 thousand words are
 * emitted); the local form gets DCC-E0605. `a[][1000] = { [100][0] = 1 }` is
 * 202000 bytes.
 *
 * DCC-EXPECT-ERROR: object size exceeds 16-bit address space
 */
#include <stdio.h>
#include <stdint.h>

int16_t a[][1000] = { [100][0] = 1 };

int main(void)
{
    printf("%d\n", (int)a[100][0]);
    return 0;
}
