typedef int row[4];
int f(void){ row a, b; { int z; z=1; (void)z; } a[1]=2; return sizeof(b); }
int main(void){ return f(); }
