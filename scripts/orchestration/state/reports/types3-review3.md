BLOCKING

# Third review of bind/rows-ctype (l3 8a6e6657 against par bc7295db and clang)

Results are written change / parent. Common lines:

```c
typedef int16_t (*Fp)(int16_t);
int16_t x=5, y=6, *xp[2]={&x,&y}, *yp[2]={&y,&x};
typedef int16_t **B[3]; typedef B *Q;
B b[2]={{xp,yp,xp},{yp,xp,yp}}, o[2]={{xp,xp,xp},{yp,yp,yp}};
typedef int16_t *P[3]; P p1={&x,&y,&x}; P *pp[2]={&p1,&p1};
```

## Right in the parent, wrong now

| | Program | Expected | Change | Parent | Cause |
|---|---|---|---|---|---|
| E3 | `typedef B *V[2]; V v={b,&b[1]}; ***(*v[0])` or `**(*v[0])[2]` (local, static, extern, global, member; elements `T **`, `S **`, `Fp *`, or a pointer to an array) | 5 | 2299, 1732 | 5 | dcc_func.c ~3668: `B *` has the type code of B, so the `[3]` of B is appended to `[2]`. There since db5b5135; reviews 1 and 2 missed it |
| E8 | `static inline int g(Q v){Q l=v; return ***l[0];}` with `g(b)` (also `**(*l)[1]`, `***(*l+1)`; also when the initializer is a global) | 5 | -829 | 5 | dcc_func.c:559: try_scan_inline_local_decl keeps out pointers to rows with `g_typedef_array_dim_count == 0`. Q has no dimensions now, so the local is replaced by a temporary that reads the wrong place. There since db5b5135. Right without `inline`, and with `B *l` |

The parent is right for these with index 0 in the outer subscript only.

## Refused by the parent, wrong code now

| | Program | Expected | Change | Cause |
|---|---|---|---|---|
| E1 | file scope `typedef int8_t (*D[N])[3]; D v={..}; D *vp=&v;`, N a sizeof with a struct definition, a function pointer or a pointer to an array | right row | wrong row | dcc_constexpr.c:52 does not save `g_funcptr_decl_is_array` and the function-pointer facts |
| E2 | `typedef int16_t T[3]; int f(T v[2+0*sizeof(int8_t (*)[3])]){return v[1][2];}` (also `Fp v[..]`, K&R, `static` or `const` in the brackets) | 6 | 2331, or a crash | same function: `g_ptr_array_dim_count`, `_dims` and `_elem_size` are not saved |
| E4 | `typedef S (*U2)[]; typedef U2 (*U1[2])[]; typedef U1 **U3; U3 v=ub; (*(*(*v[1])[1])[0])[0].v` | 2 | 0 | the BUG-443 fix covers `B *`, not `B **` |
| E5 | `int f(v) P *(*v)[]; {return *(*(*v)[1])[2];}` with `f(&pp)` (also `(*v)[2]`, and an array of Fp) | 5 | 963 | dcc_ctype.c:267 tests the base only. An array of plain pointers has no row behind a pointer; `P *` has |
| E6 | local or static local `P *(*v)[2]=&pp; *(*(*v)[1])[2]` (also `(*v)[]`) | 5 | 963, crash for Fp | as E5. Prototype parameter, member and global are right |
| E7 | file scope `Q v=o; **v[1][0]` (also static, const, `typedef Q QQ`) | 6 | 5: `v+1` has the wrong step | dcc_func.c ~4126: Q has no dimensions, so the block that finds the row is skipped. Right as a local |

## Trial fix (built in scratch)

| Fault | Change |
|---|---|
| E1, E2 | parse_typed_array_bound_expr also saves and restores `g_ptr_array_*`, `g_funcptr_decl_is_array`, `g_funcptr_is_funcret_decl`, `g_last_array_dim*`, `current_field_array_elem_size` and the function-pointer facts (the list of spec_parse_save) |
| E3 | parse_typedef_decl: append no rows of the base when `ctype` is an array whose element is a pointer with a row behind it and `array_base_type == type` |
| E5, E6 | ct_drop_typedef_row: test `row_behind_pointer(base)` or `row_behind_pointer(ct_target(t))` |
| E7 | after the block that ends at ~4138: otherwise, when `g_ptr_array_dim_count == 0`, `ctype` is a pointer to an array and the next token is not `(`, call `ct_find_row(ctype)` |
| E8 | at 559 also keep out a `g_base_ctype` that is a pointer to an array whose element code has two or more pointer levels |
| E4 | **no fix**. Refusing it, as the parent does, would be enough |

Evidence for the trial fix:

- The reproducers of E2, E3 and E5 to E8 are right. An earlier build with the same bound code cleared all 39 wrong bound programs (E1, E2).
- The assembler of the 1005 files tests/*.c is the same as that of l3.
- A fresh ninth of the typedef matrix (1913 programs) shows no fault against the parent; l3 has three there.
- Of the odd results of six other ninths, all 22 wrong/ok are right now, and 17 of 20 wrong/refused. Of the other three, two are `B **` (E4) and one is the reversed subscript below.
- **Not run:** rpy and prepush. The code is a sketch.

## Less important

- `*0[v]` with E3's typedef was right in the parent and is refused now. It joins an old fault: a reversed subscript of an array of pointers to arrays is refused or wrong in both trees.
- CHANGELOG.md says more than is true for BUG-442 (E1, E2) and BUG-443 (E3, E4, E7, E8). The texts of BUG-440 and 444 to 446 in compiler-bugs.md agree with what I see.
- tests/trowtd2.c: no undefined behaviour (gcc ASan and UBSan, clang UBSan). I see nothing that MSVC or GCC 11 would refuse; that is from reading, I did not compile it there. The parent refuses it, so it tests the change. It has none of E3, E5 to E8.
- Errors, volatile, and enum or struct definitions in a bound: diagnostics and assembler as in the parent, except three programs that only the change accepts. No crash.

## Old faults, both trees

| Program | Result |
|---|---|
| `int16_t (*v[2])[3]; (1[v])[1][1]`, `(*&1[v])[1][1]` | refused; wrong code when the array holds function pointers |
| `int f(int16_t v[N])` with a pointer-to-array type in N | `v[1]` wrong (the E2 fix repairs it) |
| `typedef B *V[2]`, `v[1]` | wrong (the E3 fix repairs most) |
| `typedef uint8_t **W1[2]; typedef W1 **W3; **(*v[1])[1]` | wrong |
| local `typedef int8_t (*D[N])[3]` with initializer, N as in E1 | refused |
| `T v[(T)2]` with an array type T; `T v[sizeof(struct nosuch)]` | accepted without a message |
| static `Fp v[1][1]={{f1}}; (*(*&0[v]))(4)` | crash |
| `int8_t (*(*f(void))[N])[3]`, K&R `int16_t (*(*v)[])[3]` | refused (BUG-446 family) |

## Covered

| Set | Programs | Right in parent: now wrong | now refused | Refused by parent, now wrong |
|---|---|---|---|---|
| Bounds (kinds, declarators, places) | 22347 | 0 | 0 | 39 |
| Random typed programs, seeds 0-2499 and 5000-8499 | 6000 | 3 | 1 | 2 |
| Typedef declarators, 7 of 9 parts | 13415 | 24 | 2 | 21 |
| Errors and state in bounds, by hand | about 90 | 0 | 0 | 0 |

Parts 6 and 8 of the typedef matrix were not run. No new Z80 ideas: this round compared results, not code.
