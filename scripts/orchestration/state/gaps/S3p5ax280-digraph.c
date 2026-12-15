#include <stdio.h>
/* S3p5ax280: digraph braces <% %> are not counted by the raw-text scan in
   narrow_dep_has_unseen_write, so the later write `e = 300;` goes unseen.
   Wrong on parent and fix: dcc prints 51, expected 307. */
int main(void) <%
    int e;
    int i;
    int r = 0;

    for (i = 0; i < 2; i++) <%
        if (i) <%
            int a[10];

            a[0] = e;
            a[1] = 7;
            r += a[0] + a[1];
        %>
        e = 300;
    %>
    printf("%d\n", r);
    return 0;
%>
