#include <stdio.h>
struct pt { int x; int y; };
union uu { int i; char c; };
int g = 7;
static int hide(int *q, int s)
{
    int r = 0;
    int a[3];
    a[0] = 1; a[1] = 2; a[2] = 3;
    struct pt st;
    st.x = 5; st.y = 6;
    { struct pt *sp = &st; struct pt **spp = &sp; r += (*spp)->y; }
    return r + st.x + s;
}

int main(void){int arr[4]; arr[0]=10;arr[1]=20;arr[2]=30;arr[3]=40; printf("%d\n",hide(arr,2)); return 0;}
