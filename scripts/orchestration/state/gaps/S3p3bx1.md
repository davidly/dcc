# S3p3bx1: -g struct table is emitted once at the first function, so later structs are dangling

Found by cr-s3p3b (hand/h01.c, h37.c). Parent behaviour (4794cd2c and 9e9f2144), not caused by S3p3a/b. Candidate bug, not logged.

```c
/* h01.c: dcc -g h01.c -o h01.mac */
int f(int x)
{
    union { int w; unsigned u; } v;
    struct { char a; int b; } s;
    v.w = x;
    s.b = v.u;
    return s.b + v.w;
}

struct G { int a; char b; } gg;
struct H { long q; struct G g; } hh;

int main(void)
{
    gg.a = 3;
    hh.g = gg;
    return f(gg.a) + hh.g.a;
}
```

Observed (`-g`): the `;@dcc-struct` table has ids 1-4 only (the four dead/real `__anon_N` entries of `f`); `;@dcc-var "_f" "v"` has type 1408 (struct id 11) and `;@dcc-global "_gg"` type 1920 (struct id 15), `"_hh"` 2176 (id 17): ids with no `;@dcc-struct` record. `emit_debug_types_once` writes the struct tables before the later structs and the real-pass copies exist.

Impact: debugger metadata for struct-typed locals/globals defined after the first function is dangling (a debugger cannot show their members). Plain output unaffected.

Direction: emit the struct/enum tables at the end of the translation unit (or per function after the real pass) from the real-pass entries; relates to Track T (S3p7/S3p8) and to S3p3a (position-keyed local anon structs make local ids stable).
