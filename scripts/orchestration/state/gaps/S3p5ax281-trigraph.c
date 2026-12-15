??=include <stdio.h>
/* S3p5ax281: trigraph braces ??< ??> are not counted by the raw-text scan
   (same hole as S3p5ax280). Wrong on parent and fix: 51, expected 307
   (clang needs -trigraphs; gnu modes ignore them). */
int main(void) ??<
    int e;
    int i;
    int r = 0;

    for (i = 0; i < 2; i++) ??<
        if (i) ??<
            int a[10];

            a[0] = e;
            a[1] = 7;
            r += a[0] + a[1];
        ??>
        e = 300;
    ??>
    printf("%d\n", r);
    return 0;
??>
