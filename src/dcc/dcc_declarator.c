/**
 * @file dcc_declarator.c
 * @brief Single front end for function-scope declarators.
 *
 * @par Role
 * Parses and resolves one declarator of a block-scope declaration for every
 * caller that used to carry its own copy: the frame-sizing scan, code
 * generation, the ast_stmt_supported probe, and function-scope statics. The
 * result describes the object (internal name, final type after the narrowing
 * and const-fold decisions, array geometry, VLA bound, function-pointer
 * prototype, storage) so that installing it cannot diverge between callers.
 *
 * @par Key entry points
 * decl_base_capture(), decl_parse_declarator(), and
 * decl_parse_static_declarator().
 *
 * @par Boundary
 * dcc_decl.c and dcc_func.c own the declarator-list loops and the initializer
 * handling; dcc_expr.c parses array dimensions and dcc_types.c parses base
 * types. Resolving consumes tokens and runs the rename, narrowing and
 * const-fold decisions in the order the legacy bodies did, so frame layout,
 * rename ordinals and MIR stay byte-identical.
 */

#include "dcc.h"
#include "dcc_mir.h"

void decl_base_capture(struct DeclBase *base, int type)
{
    base->type = type;
    base->is_volatile = g_decl.is_volatile;
    base->pointee_is_volatile = g_decl.pointee_is_volatile;
    base->pointee_volatile_mask = g_decl.pointee_volatile_mask;
}

/* Pointer stars, then a parenthesised array, a function-pointer declarator or a
 * plain identifier. Returns 0 when no identifier follows. */
static int decl_parse_head(const struct DeclBase *base, int allow_paren_array,
                           struct LocalDeclResult *r, int *ptotal, int *pstride,
                           int *parenthesized_array)
{
    int type = base->type;

    g_decl.is_volatile = base->is_volatile;
    g_decl.pointee_is_volatile = base->pointee_is_volatile;
    g_decl.pointee_volatile_mask = base->pointee_volatile_mask;
    r->direct_funcptr = 0;
    *parenthesized_array = 0;
    *ptotal = 0;
    *pstride = 0;

    while (accept('*')) {
        advance_pointer_qualifiers();
        type = type_add_ptr(type);
    }

    if (allow_paren_array &&
        parse_parenthesized_array_declarator(type, r->name, sizeof(r->name), ptotal, pstride)) {
        *parenthesized_array = 1;
    } else if (parse_funcptr_declarator(&type, r->name, sizeof(r->name))) {
        r->direct_funcptr = 1;
    } else {
        if (g_lex.tok.kind != TOK_ID)
            return 0;
        strncpy(r->name, g_lex.tok.text, sizeof(r->name) - 1);
        r->name[sizeof(r->name) - 1] = 0;
        next_token();
    }
    r->type = type;
    strncpy(r->source_name, r->name, sizeof(r->source_name) - 1);
    r->source_name[sizeof(r->source_name) - 1] = 0;
    return 1;
}

/* An array typedef contributes its length, or an extra trailing dimension when
 * the declarator has dimensions of its own (`ARR2 table[2]`). */
static void decl_compose_typedef_array(int type, int *arrlen, int *total_elems)
{
    if (*arrlen == 0 && g_typedef_array_len > 0) {
        *arrlen = g_typedef_array_len;
        *total_elems = g_typedef_array_len;
    } else if (g_last_array_dim_count > 0 && g_typedef_array_len > 0 &&
               g_last_array_dim_count < MAX_ARRAY_DIMS) {
        int inner_stride = 1;
        int elem_bytes = type_size(type);
        int di;

        g_last_array_dims[g_last_array_dim_count++] = g_typedef_array_len;
        if (target_size_multiply(*arrlen, g_typedef_array_len, arrlen))
            *total_elems = *arrlen;
        else
            error_here("object size exceeds 16-bit address space");
        /* current_field_array_elem_size (-> Sym.elem_size) reflected only this
         * declarator's own dims; redo it as the stride across every dim past the
         * first now that the typedef's dimension is appended. */
        if (elem_bytes <= 0) elem_bytes = 2;
        for (di = 1; di < g_last_array_dim_count; ++di)
            if (g_last_array_dims[di] > 0)
                inner_stride *= g_last_array_dims[di];
        current_field_array_elem_size = inner_stride * elem_bytes;
    }
}

/* Parse one declarator of a local declaration up to and including the array
 * shape and the typedef composition. Effects: see struct LocalDeclResult. The
 * block/for rename is taken before the dimensions are parsed (a dimension
 * expression can look names up). */
enum DeclResolveStatus decl_parse_declarator(const struct DeclBase *base,
                                             enum DeclMode mode,
                                             struct LocalDeclResult *r)
{
    int emit = mode != DECL_MODE_SCAN;
    int parenthesized_array;
    int parenthesized_total;
    int parenthesized_stride;
    int arrlen;
    int total_elems;
    int first_stride_bytes;
    const char *rn;

    if (!decl_parse_head(base, 1, r, &parenthesized_total, &parenthesized_stride,
                         &parenthesized_array)) {
        if (!emit)
            return DECL_RESOLVE_ABORT;
        error_here("identifier expected");
        return DECL_RESOLVE_STOP;
    }

    if (g_lex.tok.kind == '(') {
        if (emit && g_func_pass.for_decl_seq >= 0 && !r->direct_funcptr)
            g_for_decl_saw_nonobject = 1;
        if (r->direct_funcptr || parenthesized_array) {
            error_here("invalid declarator");
            return DECL_RESOLVE_STOP;
        }
        declare_block_function(r->name, r->type);
        return DECL_RESOLVE_FUNCTION;
    }

    if (g_func_pass.for_decl_seq >= 0)
        rn = enter_for_decl_rename(r->name);
    else
        rn = enter_block_decl_rename(r->name);
    if (rn != r->name)
        strncpy(r->name, rn, sizeof(r->name) - 1);
    r->name[sizeof(r->name) - 1] = 0;

    arrlen = parenthesized_array ? parenthesized_total : g_funcptr_decl_array_len;
    g_funcptr_decl_array_len = 0;
    total_elems = arrlen;
    first_stride_bytes = 0;
    if (parenthesized_array)
        first_stride_bytes = parenthesized_stride;
    else if (arrlen == 0)
        parse_array_declarator_dims(r->type, &total_elems, &first_stride_bytes, 1);
    else
        total_elems = arrlen;
    arrlen = total_elems;

    /* Local omitted-size arrays need the initializer count before allocation:
     *     char data[] = { 'a', 'b', 0 };
     */
    if (arrlen == 0 && g_last_array_dim_count > 0 && g_lex.tok.kind == '=') {
        int inner = 1;
        int di;
        int rows;

        for (di = 1; di < g_last_array_dim_count; ++di) {
            if (g_last_array_dims[di] > 0)
                inner *= g_last_array_dims[di];
        }
        if (inner <= 0) inner = 1;

        rows = initializer_array_extent(r->type, inner);
        if (rows > 0) {
            if (!target_size_multiply(rows, inner, &arrlen))
                error_here("object size exceeds 16-bit address space");
            total_elems = arrlen;
            g_last_array_dims[0] = rows;
        }
    }

    /* Only the code-generation body clamps a negative stride. */
    if (emit && first_stride_bytes <= 0)
        first_stride_bytes = 0;
    current_field_array_elem_size = first_stride_bytes;

    decl_compose_typedef_array(r->type, &arrlen, &total_elems);

    r->arrlen = arrlen;
    r->total_elems = total_elems;
    return DECL_RESOLVE_OBJECT;
}

/* Function-scope static: no parenthesised array, function declarator, rename
 * before the dimensions, omitted-size extent, narrowing or const folding. A
 * run-time bound is an error. */
enum DeclResolveStatus decl_parse_static_declarator(const struct DeclBase *base,
                                                    struct LocalDeclResult *r)
{
    int unused_ptotal;
    int unused_pstride;
    int unused_paren;
    int arrlen;
    int total_elems;
    int first_stride_bytes;

    if (!decl_parse_head(base, 0, r, &unused_ptotal, &unused_pstride, &unused_paren))
        return DECL_RESOLVE_ABORT;

    arrlen = g_funcptr_decl_array_len;
    g_funcptr_decl_array_len = 0;
    first_stride_bytes = 0;
    if (arrlen == 0)
        parse_array_declarator_dims(r->type, &arrlen, &first_stride_bytes, 1);
    current_field_array_elem_size = first_stride_bytes;
    if (g_vla_pending) {
        /* A static array cannot have a run-time bound: its storage is a fixed
         * global, not stack-allocated. Clear the flag so it does not leak into
         * the next declarator. */
        error_here("variable length array declaration cannot have static storage duration");
        g_vla_pending = 0;
        arrlen = 0;
    }
    total_elems = arrlen;
    decl_compose_typedef_array(r->type, &arrlen, &total_elems);

    r->arrlen = arrlen;
    r->total_elems = total_elems;
    return DECL_RESOLVE_OBJECT;
}

/* Decide the declarator's final type and whether it needs a new frame slot.
 * Effects on top of decl_parse_declarator: the three try_narrow_* look-aheads
 * (speculative AST builds that restore the lexer and the SpecParseState
 * counters), find_local_decl, the SCAN-only redefinition diagnostic, and
 * try_const_fold_local, which may add a known local and consume the
 * initializer. EMIT sizes the object only when nothing exists yet (and checks
 * completeness); SCAN sizes it before the lookup. */
enum DeclResolveStatus decl_resolve_declarator(const struct DeclBase *base,
                                               enum DeclMode mode,
                                               struct LocalDeclResult *r)
{
    enum DeclResolveStatus status;
    int emit = mode != DECL_MODE_SCAN;
    int type;
    int bytes = 0;
    struct Sym *s;

    memset(r, 0, sizeof(*r));
    status = decl_parse_declarator(base, mode, r);
    if (status != DECL_RESOLVE_OBJECT)
        return status;
    type = r->type;

    /* Scan and emit must reach the same conclusion for the same declarator:
     * both re-run the same speculative parse over the same source text. */
    if (!g_decl.is_extern && !g_decl.is_volatile &&
        try_narrow_local_int_array(r->source_name, type, r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
        /* The first stride was computed from the pre-narrowing int element
         * size; clear it so Sym.elem_size follows the narrowed type. */
        current_field_array_elem_size = 0;
    } else if (!g_decl.is_extern && !g_decl.is_volatile &&
               try_narrow_register_scalar(r->source_name, type, g_decl.is_register,
                                          r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
    } else if (!g_decl.is_extern && !g_decl.is_volatile &&
               try_narrow_for_counter(r->name, type, r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
        r->narrowed_as_counter = 1;
    }
    r->type = type;

    if (!emit) {
        bytes = type_size(type);
        if (r->total_elems > 0) bytes *= r->total_elems;
        if (g_vla_pending) bytes = 2;   /* VLA: reserve only a pointer slot */

        /* A name already present in the innermost open block is a redefinition
         * (C89 6.1.2.2); find_local_decl() ignores for-init renames. Report it
         * once, at the top-level scan, then reuse the symbol for recovery. */
        s = find_local_decl(r->name);
        if (s && !scan_mode) {
            char redef_msg[96];
            sprintf(redef_msg, "redefinition of '%s'", r->source_name);
            error_here(redef_msg);
        }
        if (!s)
            s = try_const_fold_local(r->name, r->source_name, type,
                                     r->arrlen != 0 || g_last_array_dim_count != 0);
    } else {
        s = find_local_decl(r->name);
        if (!s)
            s = try_const_fold_local(r->name, r->source_name, type,
                                     r->total_elems > 0 || g_last_array_dim_count > 0);
        if (!s) {
            check_local_object_complete(r->source_name, type);
            bytes = type_size(type);
            if (g_vla_pending)
                bytes = 2;              /* VLA: reserve only a pointer slot */
            else if (r->total_elems > 0)
                bytes = object_array_size(type, r->total_elems);
        }
    }
    r->bytes = bytes;
    r->existing = s;
    return DECL_RESOLVE_OBJECT;
}

/* Function-scope static: size the storage, find an existing alias, pick the
 * backing global's name (consumes static_local_seq unless the alias already has
 * one) and rename. enter_static_local_rename pushes the rename stack and may
 * fatal. */
enum DeclResolveStatus decl_resolve_static_declarator(const struct DeclBase *base,
                                                      struct LocalDeclResult *r)
{
    enum DeclResolveStatus status;
    const char *renamed;
    struct Sym *l;
    int type;
    int arrlen;
    int bytes;

    memset(r, 0, sizeof(*r));
    status = decl_parse_static_declarator(base, r);
    if (status != DECL_RESOLVE_OBJECT)
        return status;
    type = r->type;
    arrlen = r->arrlen;

    bytes = type_size(type);
    if (arrlen > 0)
        bytes = object_array_size(type, arrlen);
    else if (g_last_array_dim_count > 0)
        bytes = 0;
    else if (arrlen < 0)
        bytes = 0;
    r->bytes = bytes;

    l = find_local_decl(r->name);
    if (l && l->link_name[0]) {
        strncpy(r->backing_name, l->link_name, sizeof(r->backing_name) - 1);
        r->backing_name[sizeof(r->backing_name) - 1] = 0;
    } else {
        sprintf(r->backing_name, "__sl%d_%d", g_func_pass.static_local_func_index,
                g_func_pass.static_local_seq++);
    }

    renamed = enter_static_local_rename(r->source_name, r->backing_name);
    strncpy(r->name, renamed, sizeof(r->name) - 1);
    r->name[sizeof(r->name) - 1] = 0;
    r->existing = find_local_decl(r->name);
    return DECL_RESOLVE_OBJECT;
}
