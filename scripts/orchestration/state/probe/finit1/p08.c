struct T { int k; int m[3]; };
struct T gt = { .m[1] = 3, 4, .k = 9 };
int main(void){ struct T t = { .m[1] = 3, 4, .k = 9 }; return t.m[2] + gt.m[2]; }
