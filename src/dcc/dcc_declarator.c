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
 * decl_base_capture(), decl_resolve_declarator(), decl_resolve_static_declarator(),
 * decl_install_local(), decl_prune_unreferenced_local(), decl_install_static()
 * and decl_finish_static(). DECL_ENV_LIVE is the environment every current
 * caller passes.
 *
 * @par Boundary
 * dcc_decl.c and dcc_func.c own the declarator-list loops and the initializer
 * handling; dcc_expr.c parses array dimensions and dcc_types.c parses base
 * types. Resolve is not read-only: it consumes tokens and writes the parser
 * globals (array geometry, function-pointer prototype, VLA bound). The replay
 * operations (local lookup, rename stack and counters, const-fold decision,
 * narrowing look-aheads, block function declaration, static backing name) go
 * through a struct DeclEnv, whose live implementation is today's replay
 * behaviour. It still depends directly on g_decl, g_func_pass.for_decl_seq and
 * g_for_decl_saw_nonobject (for-init detection), scan_mode, error_here and
 * check_local_object_complete (diagnostics), local_name_used_ahead (prune
 * decision), and decl_parse_static_declarator takes no environment. Only the
 * install creates frame slots and locals (including a folded const) and only
 * the caller pops a pruned one, so frame layout, rename ordinals and MIR stay
 * byte-identical.
 */

#include "dcc.h"
#include "dcc_mir.h"
#include "dcc_ast.h"

void decl_base_capture(struct DeclBase *base, int type)
{
    base->type = type;
    base->ctype = ct_base(type);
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
    r->funcret = 0;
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
    } else if (parse_block_funcptr_declarator(&type, r->name, sizeof(r->name), &r->funcret)) {
        r->direct_funcptr = 1;
    } else {
        if (g_lex.tok.kind != TOK_ID)
            return 0;
        g_s3p1_name_pos = g_lex.tok_start_pos;
        strncpy(r->name, g_lex.tok.text, sizeof(r->name) - 1);
        r->name[sizeof(r->name) - 1] = 0;
        next_token();
    }
    r->s3p1_pos = g_s3p1_name_pos;
    r->type = type;
    strncpy(r->source_name, r->name, sizeof(r->source_name) - 1);
    r->source_name[sizeof(r->source_name) - 1] = 0;
    return 1;
}

/* A function-pointer array `(*name[N])(...)` has its length from the
 * declarator parse, so parse_array_declarator_dims never runs for it: give it
 * its own one-dimension geometry instead of the previous declarator's. */
static void decl_set_funcptr_array_dims(int len)
{
    memset(g_last_array_dims, 0, sizeof(g_last_array_dims));
    g_last_array_dims[0] = len;
    g_last_array_dim_count = 1;
}

/* True when the declarator's pointers sit over an array typedef (`grid *p`,
 * `grid **pp`, `grid *pa[2]`): the typedef then describes the pointee, not
 * the object. */
static int decl_typedef_array_behind_pointer(int type)
{
    return g_typedef_array_dim_count > 0 &&
           type_ptr_depth(type) > type_ptr_depth(g_typedef_base_type);
}

/* Elements an array typedef adds to each element of the declared object (1
 * when the typedef is not the element type). */
static int decl_typedef_elem_count(int type)
{
    if (g_typedef_array_len <= 0 || decl_typedef_array_behind_pointer(type))
        return 1;
    return g_typedef_array_len;
}

/* An array typedef contributes its dimensions: on its own, as the object's
 * shape (`grid q`) or, for `grid *p`, as the pointee's row geometry; trailing
 * the declarator's own dimensions otherwise (`ARR2 table[2]`). A pointer to a
 * pointer, or an array of pointers, over the typedef keeps no row geometry. */
static void decl_compose_typedef_array(int type, int *arrlen, int *total_elems)
{
    int behind_pointer = decl_typedef_array_behind_pointer(type);

    /* The table type of `row *t[2]` and `row **pp` keeps the row. */
    if (behind_pointer && (*arrlen != 0 || g_last_array_dim_count > 0 ||
        type_ptr_depth(type) != type_ptr_depth(g_typedef_base_type) + 1))
        return;
    if (behind_pointer) {
        /* `grid *p`: a pointer to the typedef's array, with the same row
         * geometry as `T (*p)[N][M]`, not an array of pointers. */
        TypedefParseState base;

        typedef_parse_save(&base);
        append_typedef_row(&base);
        return;
    }
    if (*arrlen == 0 && g_last_array_dim_count == 0 && g_typedef_array_len > 0) {
        int di;

        *arrlen = g_typedef_array_len;
        *total_elems = g_typedef_array_len;
        /* Carry the typedef's own geometry so the object is shaped exactly as
         * the directly declared `T name[N][M]`. */
        if (g_typedef_array_dim_count > 0) {
            int inner_stride = 1;
            int elem_bytes = type_size(type);

            g_last_array_dim_count = g_typedef_array_dim_count;
            memcpy(g_last_array_dims, g_typedef_array_dims, sizeof(g_last_array_dims));
            if (elem_bytes <= 0) elem_bytes = 2;
            for (di = 1; di < g_last_array_dim_count; ++di)
                if (g_last_array_dims[di] > 0)
                    inner_stride *= g_last_array_dims[di];
            current_field_array_elem_size = inner_stride * elem_bytes;
        }
    } else if (g_last_array_dim_count > 0 && g_typedef_array_len > 0) {
        int inner_stride = 1;
        int elem_bytes = type_size(type);
        int di;

        if (g_last_array_dim_count + g_typedef_array_dim_count > MAX_ARRAY_DIMS) {
            error_here("too many array dimensions");
            return;
        }
        for (di = 0; di < g_typedef_array_dim_count; ++di)
            g_last_array_dims[g_last_array_dim_count++] = g_typedef_array_dims[di];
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

/* `typedef T A[]; A v = { ... };` is `T v[] = { ... };`: moves the dimensions of
 * such a typedef to the declarator. */
static void decl_take_open_typedef(int type, int *arrlen, int *stride)
{
    int i;

    if (*arrlen != 0 || g_last_array_dim_count != 0 || g_typedef_array_dim_count <= 0 ||
        g_typedef_array_dims[0] != 0 || decl_typedef_array_behind_pointer(type))
        return;
    g_last_array_dim_count = g_typedef_array_dim_count;
    memcpy(g_last_array_dims, g_typedef_array_dims, sizeof(g_last_array_dims));
    g_typedef_array_dim_count = 0;
    if (g_last_array_dim_count == 1)
        *arrlen = g_last_array_dims[0] = char_array_string_initializer_size(type);
    *stride = type_size(type);
    for (i = 1; i < g_last_array_dim_count; ++i)
        *stride *= g_last_array_dims[i];
}

/* The element count of an array whose first dimension its initializer gives:
 *     char data[] = { 'a', 'b', 0 };
 * completes g_last_array_dims[0] and returns the total, or `arrlen` when the
 * declarator is anything else. The lexer stays on the `=`. An `extern` takes
 * it from the declaration of `name` at file scope. */
static int decl_omitted_extent(const char *name, int type, int arrlen)
{
    int inner = 1;
    int elem_count;
    int extent_dims[MAX_ARRAY_DIMS];
    int extent_dim_count;
    int di;
    int rows;

    if (arrlen != 0 || g_last_array_dim_count <= 0 ||
        (g_lex.tok.kind != '=' && !g_decl.is_extern))
        return arrlen;
    for (di = 1; di < g_last_array_dim_count; ++di) {
        if (g_last_array_dims[di] > 0)
            inner *= g_last_array_dims[di];
    }
    if (g_decl.is_extern) {
        g_last_array_dims[0] = declared_array_length(find_global(name));
        return g_last_array_dims[0] * inner;
    }

    /* An array-typedef element holds its own element count per row; the
     * typedef composition afterwards multiplies the size by it. For the extent
     * scan it is one more trailing dimension. */
    elem_count = decl_typedef_elem_count(type);
    extent_dim_count = g_last_array_dim_count;
    memcpy(extent_dims, g_last_array_dims, sizeof(int) * (size_t)extent_dim_count);
    if (elem_count > 1 && g_typedef_array_dim_count > 0 &&
        extent_dim_count + g_typedef_array_dim_count <= MAX_ARRAY_DIMS) {
        for (di = 0; di < g_typedef_array_dim_count; ++di)
            extent_dims[extent_dim_count++] = g_typedef_array_dims[di];
    } else if (elem_count > 1 && extent_dim_count < MAX_ARRAY_DIMS) {
        extent_dims[extent_dim_count++] = elem_count;
    }
    ++asm_suppress_depth; /* the initializer is parsed again and reports its errors */
    rows = initializer_array_extent(type, extent_dims, extent_dim_count);
    --asm_suppress_depth;
    if (rows > 0) {
        if (!target_size_multiply(rows, inner, &arrlen))
            error_here("object size exceeds 16-bit address space");
        g_last_array_dims[0] = rows;
    }
    return arrlen;
}

static const char *decl_live_rename_local(const char *name)
{
    return g_func_pass.for_decl_seq >= 0 ? enter_for_decl_rename(name)
                                         : enter_block_decl_rename(name);
}

static void decl_live_static_backing_name(char *buf, size_t size)
{
    snprintf(buf, size, "__sl%d_%d", g_func_pass.static_local_func_index,
             g_func_pass.static_local_seq++);
}

const struct DeclEnv DECL_ENV_LIVE = {
    find_local_decl,
    decl_live_rename_local,
    enter_static_local_rename,
    decl_live_static_backing_name,
    decide_const_fold_local,
    try_narrow_local_int_array,
    try_narrow_register_scalar,
    try_narrow_for_counter,
    local_name_used_ahead,
    declare_block_function
};

/* Parse one declarator of a local declaration up to and including the array
 * shape and the typedef composition. Effects: see struct LocalDeclResult. The
 * block/for rename is taken before the dimensions are parsed (a dimension
 * expression can look names up). */
static enum DeclResolveStatus decl_parse_declarator(const struct DeclEnv *env,
                                                    const struct DeclBase *base,
                                                    enum DeclMode mode,
                                                    struct LocalDeclResult *r)
{
    int capturing = mode != DECL_MODE_SCAN;
    int parenthesized_array;
    int parenthesized_total;
    int parenthesized_stride;
    int arrlen;
    int total_elems;
    int first_stride_bytes;
    const char *rn;

    if (!decl_parse_head(base, 1, r, &parenthesized_total, &parenthesized_stride,
                         &parenthesized_array)) {
        if (!capturing)
            return DECL_RESOLVE_ABORT;
        error_here("identifier expected");
        return DECL_RESOLVE_STOP;
    }

    if (r->funcret) {
        if (capturing && g_func_pass.for_decl_seq >= 0)
            g_for_decl_saw_nonobject = 1;
        env->declare_function(r->name, r->type, 1);
        return DECL_RESOLVE_FUNCTION;
    }

    if (g_lex.tok.kind == '(') {
        if (capturing && g_func_pass.for_decl_seq >= 0 && !r->direct_funcptr)
            g_for_decl_saw_nonobject = 1;
        if (r->direct_funcptr || parenthesized_array) {
            error_here("invalid declarator");
            return DECL_RESOLVE_STOP;
        }
        env->declare_function(r->name, r->type, 0);
        return DECL_RESOLVE_FUNCTION;
    }

    rn = env->rename_local(r->name);
    if (rn != r->name)
        strncpy(r->name, rn, sizeof(r->name) - 1);
    r->name[sizeof(r->name) - 1] = 0;

    arrlen = parenthesized_array ? parenthesized_total : g_funcptr_decl_array_len;
    g_funcptr_decl_array_len = 0;
    total_elems = arrlen;
    first_stride_bytes = 0;
    if (parenthesized_array)
        first_stride_bytes = parenthesized_stride;
    else if (arrlen == 0 && !(r->direct_funcptr && g_funcptr_decl_is_array)) {
        parse_array_declarator_dims(r->type, &total_elems, &first_stride_bytes, 1);
        decl_take_open_typedef(r->type, &total_elems, &first_stride_bytes);
    } else {
        total_elems = arrlen;
        decl_set_funcptr_array_dims(arrlen);
    }
    arrlen = total_elems;

    if (arrlen == 0)
        total_elems = arrlen = decl_omitted_extent(r->source_name, r->type, arrlen);

    /* Only the code-generation body clamps a negative stride. */
    if (capturing && first_stride_bytes <= 0)
        first_stride_bytes = 0;
    current_field_array_elem_size = first_stride_bytes;

    decl_compose_typedef_array(r->type, &arrlen, &total_elems);

    r->arrlen = arrlen;
    r->total_elems = total_elems;
    return DECL_RESOLVE_OBJECT;
}

/* Function-scope static: no parenthesised array, function declarator, rename
 * before the dimensions, narrowing or const folding. A run-time bound is an
 * error. */
static enum DeclResolveStatus decl_parse_static_declarator(const struct DeclBase *base,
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
    if (arrlen == 0 && !(r->direct_funcptr && g_funcptr_decl_is_array)) {
        parse_array_declarator_dims(r->type, &arrlen, &first_stride_bytes, 1);
        decl_take_open_typedef(r->type, &arrlen, &first_stride_bytes);
    } else {
        decl_set_funcptr_array_dims(arrlen);
    }
    current_field_array_elem_size = first_stride_bytes;
    if (g_vla_pending) {
        /* A static array cannot have a run-time bound: its storage is a fixed
         * global, not stack-allocated. Clear the flag so it does not leak into
         * the next declarator. */
        error_here("variable length array declaration cannot have static storage duration");
        g_vla_pending = 0;
        arrlen = 0;
    }
    arrlen = decl_omitted_extent(r->source_name, r->type, arrlen);
    total_elems = arrlen;
    decl_compose_typedef_array(r->type, &arrlen, &total_elems);

    r->arrlen = arrlen;
    r->total_elems = total_elems;
    return DECL_RESOLVE_OBJECT;
}

/* Whether the initializer at the lexer is one that the constant parser can read
 * without a trace: a compound literal takes a stack slot, a `sizeof` can
 * declare a tag. */
static int decl_init_is_plain(void)
{
    LexState lex = lex_save();
    int depth = 0;
    int count;
    int kind = g_lex.tok.kind;

    for (count = 0; count < 32 && kind != TOK_EOF; ++count) {
        if ((depth == 0 && (kind == ',' || kind == ';')) || kind == '{' ||
            kind == TOK_SIZEOF || kind == TOK_STR || kind == TOK_WSTR)
            break;
        depth += (kind == '(') - (kind == ')');
        next_token();
        kind = g_lex.tok.kind;
    }
    lex_restore(&lex);
    return depth == 0 && (kind == ',' || kind == ';');
}

/* Whether the declarator of `type` that ends at the lexer has an initializer
 * other than a constant from 0 to 255. */
static int decl_init_over_byte(int type)
{
    LexState lex;
    unsigned long value = 0;
    int is_long = g_tok_long_suffix;
    int is_unsigned = g_tok_unsigned_suffix;
    int fits;

    if (g_lex.tok.kind != '=')
        return 0;
    if (type_ptr_depth(type) != 0 || !type_is_const_scalar_candidate(type))
        return 1;
    lex = lex_save();
    next_token();
    fits = decl_init_is_plain() && try_parse_local_const_initializer(type, &value) &&
           value <= 255;
    lex_restore(&lex);
    g_tok_long_suffix = is_long;
    g_tok_unsigned_suffix = is_unsigned;
    return !fits;
}

/* Copy the parser globals the install reads. Runs at the end of resolve, the
 * point where the installers read them live. */
void decl_snapshot_globals(struct LocalDeclResult *r)
{
    r->end_pos = g_lex.tok_start_pos;
    r->init_over_byte = decl_init_over_byte(r->type);
    r->elem_stride = current_field_array_elem_size;
    r->dim_count = g_last_array_dim_count;
    memcpy(r->dims, g_last_array_dims, sizeof(r->dims));
    r->ptr_dim_count = g_ptr_array_dim_count;
    r->ptr_elem_size = g_ptr_array_elem_size;
    memcpy(r->ptr_dims, g_ptr_array_dims, sizeof(r->ptr_dims));
    r->vla_pending = g_vla_pending;
    r->vla_bound.posi = g_vla_dim_posi;
    r->vla_bound.tok_start_pos = g_vla_dim_tok_start;
    r->vla_bound.line_no = g_vla_dim_line;
    r->vla_bound.tok_line = g_vla_dim_tok_line;
    r->vla_bound.tok = g_vla_dim_tok;
    funcptr_prototype_snapshot_capture(&r->funcptr);
    r->is_extern = g_decl.is_extern;
    r->is_register = g_decl.is_register;
    r->is_volatile = g_decl.is_volatile;
    r->pointee_is_volatile = g_decl.pointee_is_volatile;
    r->pointee_volatile_mask = g_decl.pointee_volatile_mask;
}

static void decl_audit(const char *what, int ctype, int type, const struct LocalDeclResult *r)
{
    if (r->dim_count > 0)
        ct_audit(what, r->source_name, ctype, type, r->dims, r->dim_count);
    else
        ct_audit(what, r->source_name, ctype, type, r->ptr_dims, r->ptr_dim_count);
}

/* Decide the declarator's final type and whether it needs a new frame slot.
 * Effects on top of decl_parse_declarator, all through env except the lexer:
 * the three narrowing look-aheads (speculative AST builds that restore the
 * lexer and the SpecParseState globals), the local lookup, the SCAN-only
 * redefinition diagnostic, and the const-fold decision, which consumes the
 * initializer when it folds. The folded local, the frame slot and the prune
 * are the install's and the caller's: r->is_const_folded/const_value and
 * r->pruned only record the decisions. CAPTURE sizes the object only when
 * nothing exists yet (and checks completeness); SCAN sizes it before the
 * lookup. */
enum DeclResolveStatus decl_resolve_declarator(const struct DeclEnv *env,
                                               const struct DeclBase *base,
                                               enum DeclMode mode,
                                               struct LocalDeclResult *r)
{
    enum DeclResolveStatus status;
    int capturing = mode != DECL_MODE_SCAN;
    int type;
    int ctype = 0;
    TypedefParseState typedef_facts;
    int bytes = 0;
    int has_array;
    struct Sym *s;
    long s3_end;
    int s3_init;
    int s3_declared;

    memset(r, 0, sizeof(*r));
    ctype = ct_declarator_if_needed(base->ctype);
    typedef_parse_save(&typedef_facts);
    ct_hide_typedef_array(base->ctype, ctype);
    status = decl_parse_declarator(env, base, mode, r);
    ct_settle_row(ctype);
    typedef_parse_restore(&typedef_facts);
    s3_end = g_lex.tok_start_pos;
    s3_init = g_lex.tok.kind == '=';
    if (status == DECL_RESOLVE_FUNCTION)
        s3p1_decl((int)mode, 0, 1, r->type, r, s3_end, 0);
    if (status != DECL_RESOLVE_OBJECT)
        return status;
    type = r->type;
    s3_declared = type;

    /* Scan and capture must reach the same conclusion for the same declarator:
     * both re-run the same speculative parse over the same source text. */
    if (!g_decl.is_extern && !g_decl.is_volatile &&
        env->narrow_int_array(r->source_name, type, r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
        r->narrow_kind = 1;
        /* The first stride was computed from the pre-narrowing int element
         * size; clear it so Sym.elem_size follows the narrowed type. */
        current_field_array_elem_size = 0;
    } else if (!g_decl.is_extern && !g_decl.is_volatile &&
               env->narrow_register_scalar(r->source_name, type, g_decl.is_register,
                                           r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
        r->narrow_kind = 2;
    } else if (!g_decl.is_extern && !g_decl.is_volatile &&
               /* A renamed counter, of a nested block, stays an int: a byte
                * makes most such loops slower. */
               strcmp(r->name, r->source_name) == 0 &&
               env->narrow_for_counter(r->name, type, r->arrlen, r->total_elems)) {
        type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED;
        r->narrowed_as_counter = 1;
        r->narrow_kind = 3;
    }
    r->type = type;

    if (!capturing) {
        bytes = type_size(type);
        if (r->total_elems > 0) bytes *= r->total_elems;
        if (g_vla_pending) bytes = 2;   /* VLA: reserve only a pointer slot */

        /* A name already present in the innermost open block is a redefinition
         * (C89 6.1.2.2); find_local_decl() ignores for-init renames. Report it
         * once, at the top-level scan, then reuse the symbol for recovery. */
        s = env->find_local(r->name);
        if (s && !scan_mode) {
            char redef_msg[96];
            sprintf(redef_msg, "redefinition of '%s'", r->source_name);
            error_here(redef_msg);
        }
        has_array = r->arrlen != 0 || g_last_array_dim_count != 0;
    } else {
        s = env->find_local(r->name);
        has_array = r->total_elems > 0 || g_last_array_dim_count > 0;
    }
    if (!s)
        r->is_const_folded = env->const_fold(r->source_name, type, has_array, &r->const_value);
    if (capturing && !s && !r->is_const_folded) {
        check_local_object_complete(r->source_name, type);
        bytes = type_size(type);
        if (g_vla_pending)
            bytes = 2;              /* VLA: reserve only a pointer slot */
        else if (r->total_elems > 0)
            bytes = object_array_size(type, r->total_elems);
    }
    r->bytes = bytes;
    r->existing = s;
    decl_snapshot_globals(r);
    r->ctype = ct_is_kept(ctype) ? ctype : 0;
    if (ct_audit_enabled())
        decl_audit("local", ctype, s3_declared, r);

    /* Pruning is decided here, at the position the caller reaches it from: no
     * initializer follows, so nothing has consumed tokens since. */
    if (!s && !r->is_const_folded && g_lex.tok.kind != '=') {
        int is_vla = capturing ? (r->vla_pending && (r->arrlen > 0 || r->dim_count > 0))
                               : r->vla_pending;

        r->pruned = !is_vla && !env->used_ahead(r->source_name);
    }
    s3p1_decl((int)mode, 0, 0, s3_declared, r, s3_end, s3_init);
    return DECL_RESOLVE_OBJECT;
}

/* Function-scope static: size the storage, find an existing alias, pick the
 * backing global's name (env->static_backing_name, unless the alias already
 * has one) and rename (env->rename_static). Live, the backing name consumes
 * static_local_seq and the rename pushes the rename stack and may fatal. */
enum DeclResolveStatus decl_resolve_static_declarator(const struct DeclEnv *env,
                                                      const struct DeclBase *base,
                                                      struct LocalDeclResult *r)
{
    enum DeclResolveStatus status;
    const char *renamed;
    struct Sym *l;
    int type;
    int ctype = 0;
    TypedefParseState typedef_facts;
    int arrlen;
    int bytes;
    long s3_end;
    int s3_init;

    memset(r, 0, sizeof(*r));
    ctype = ct_declarator_if_needed(base->ctype);
    typedef_parse_save(&typedef_facts);
    ct_hide_typedef_array(base->ctype, ctype);
    status = decl_parse_static_declarator(base, r);
    ct_settle_row(ctype);
    typedef_parse_restore(&typedef_facts);
    if (status != DECL_RESOLVE_OBJECT)
        return status;
    s3_end = g_lex.tok_start_pos;
    s3_init = g_lex.tok.kind == '=';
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

    l = env->find_local(r->name);
    if (l && l->link_name[0]) {
        strncpy(r->backing_name, l->link_name, sizeof(r->backing_name) - 1);
        r->backing_name[sizeof(r->backing_name) - 1] = 0;
    } else {
        env->static_backing_name(r->backing_name, sizeof(r->backing_name));
    }

    renamed = env->rename_static(r->source_name, r->backing_name);
    strncpy(r->name, renamed, sizeof(r->name) - 1);
    r->name[sizeof(r->name) - 1] = 0;
    r->existing = env->find_local(r->name);
    decl_snapshot_globals(r);
    r->ctype = ct_is_kept(ctype) ? ctype : 0;
    if (ct_audit_enabled())
        decl_audit("static", ctype, type, r);
    s3p1_decl(-1, 1, 0, type, r, s3_end, s3_init);
    return DECL_RESOLVE_OBJECT;
}

/* Capture a C99 variable-length array allocation. parse_array_declarator_dims
 * skipped the (non-constant) first-dimension expression; re-seek the lexer to it
 * and parse it with the VLA symbol as the MIR target. MIR owns element-size
 * scaling, stack allocation, and recording the base pointer and byte size in
 * the hidden frame slots. Scope capture owns reclamation through `#vlasp`. */
static void capture_vla_alloc(struct Sym *s, const struct VlaBoundSnapshot *bound)
{
    long r_posi = g_lex.posi;
    long r_tok_start = g_lex.tok_start_pos;
    int r_line = g_lex.line_no;
    int r_tok_line = g_lex.tok_line;
    struct Token r_tok = g_lex.tok;

    g_lex.posi = bound->posi;
    g_lex.tok_start_pos = bound->tok_start_pos;
    g_lex.line_no = bound->line_no;
    g_lex.tok_line = bound->tok_line;
    g_lex.tok = bound->tok;

    mir_set_vla_target(s);
    {
        int errors_before = errors;

        ast_capture_initializer_expr();
        /* The dimension scan skipped to the ']' unparsed, so check here that the
         * bound is one expression: `int a[3 x];` was accepted, and
         * `int a[3 g(), 9];` stopped with "MIR emission is required"
         * (syntax-crash-fuzz seed 3201477). */
        if (errors == errors_before && g_lex.tok.kind != ']')
            error_here("expected ']'");
    }

    g_lex.posi = r_posi;
    g_lex.tok_start_pos = r_tok_start;
    g_lex.line_no = r_line;
    g_lex.tok_line = r_tok_line;
    g_lex.tok = r_tok;
}

/* Allocate (or reuse) the symbol for a resolved local declarator. Effects, in
 * order: a folded const gets its zero-storage local; otherwise the frame slot
 * (add_local_alloc / add_block_extern_alias), function
 * pointer prototype, qualifiers, array and VLA geometry, `#vlasz`, the scope's
 * `#vlasp` save slot, the VLA bound temporaries (SCAN) or save-SP capture (CAPTURE),
 * `#addrcache`; then CAPTURE notes the symbol in MIR and emits debug
 * information, unless it is pruned; finally g_ptr_array_* is cleared and an
 * CAPTURE VLA is allocated and g_vla_pending cleared. SCAN never sets
 * is_register, never notes MIR and never clears g_vla_pending. */
struct Sym *decl_install_local(struct LocalDeclResult *r, enum DeclMode mode)
{
    int capturing = mode == DECL_MODE_CAPTURE;
    struct Sym *s = r->existing;

    r->freshly_allocated = 0;
    if (s == NULL && r->is_const_folded) {
        s = add_local_known(r->name, r->type, SC_LOCAL, 0, 0);
        s->s3p1_pos = r->s3p1_pos;
        s->is_const_value = 1;
        s->const_value = r->const_value;
    }
    if (s == NULL) {
        s = r->is_extern
            ? add_block_extern_alias(r->name, r->source_name, r->type, r->bytes)
            : add_local_alloc(r->name, r->type, r->bytes);
        copy_funcptr_prototype_snapshot_to_sym(s, r->direct_funcptr, &r->funcptr);
        s->ctype = r->ctype;
        s->is_volatile = r->is_volatile;
        s->pointee_is_volatile = r->pointee_is_volatile;
        s->pointee_volatile_mask = r->pointee_volatile_mask;
        if (capturing)
            s->is_register = r->is_register;
        s->is_narrowed_for_counter = r->narrowed_as_counter;
        r->freshly_allocated = 1;
        s->decl_pos = r->end_pos;
        s->init_over_byte = r->init_over_byte;
        s->s3p1_pos = r->s3p1_pos;
        if (r->arrlen > 0 || r->dim_count > 0) {
            int i;

            s->is_array = 1;
            s->array_len = r->arrlen;
            s->elem_size = r->elem_stride ? r->elem_stride : type_size(r->type);
            if (s->elem_size <= 0) s->elem_size = 2;
            s->dim_count = r->dim_count;
            for (i = 0; i < MAX_ARRAY_DIMS; ++i)
                s->dims[i] = (i < r->dim_count) ? r->dims[i] : 0;
            if (r->vla_pending) {
                struct Sym *size_slot;

                /* The slot holds a runtime pointer to the block. Keep the
                 * elem_size set above (element size for a[n], constant row
                 * stride for a[n][C]) so indexing and the allocation size are
                 * right for the variable outer dimension. */
                s->is_vla = 1;
                s->array_len = 0;
                if (s->elem_size <= 0) s->elem_size = 1;
                size_slot = add_local_alloc("#vlasz", TYPE_INT, 2);
                s->vla_size_offset = size_slot->offset;
                if (capturing) {
                    /* Save SP once per scope, before its first VLA, so the
                     * scope's VLAs can be reclaimed at block/loop exit. */
                    int vsp_off = vla_scope_ensure_save_slot();

                    if (vsp_off != 0)
                        capture_vla_save_sp(vsp_off);
                } else {
                    /* Reserve the same slots as code generation. */
                    vla_scope_ensure_save_slot();
                    scan_vla_bound_temporaries(&r->vla_bound);
                }
            } else if (!r->pruned) {
                /* A VLA's slot holds a runtime pointer, not a fixed address, so
                 * address caching only applies to ordinary fixed arrays. A
                 * pruned one has to stay the last local, for the caller to pop. */
                maybe_reserve_addr_cache_for_array(s, r->name);
            }
        } else if (r->ptr_dim_count > 0) {
            int pi;

            s->elem_size = r->ptr_elem_size;
            s->dim_count = r->ptr_dim_count;
            for (pi = 0; pi < MAX_ARRAY_DIMS; ++pi)
                s->dims[pi] = (pi < r->ptr_dim_count) ? r->ptr_dims[pi] : 0;
        }
    }

    /* The caller pops a pruned local and later locals get its bytes: neither MIR
     * nor the debugger may take them for an object of its own. */
    if (capturing && !r->pruned) {
        if (r->freshly_allocated || (opt_debug_lines && s && s->is_const_value)) {
            sym_note_debug_name(s, r->source_name);
            mir_note_declared_symbol(s);
            mir_note_declared_alias(r->source_name, s);
            emit_debug_variable(s);
        } else if (s && s->is_const_value) {
            /* A folded local still binds uses in a deferred block even though
             * it never gets a frame slot. */
            mir_note_declared_alias(r->source_name, s);
        }
        if (r->narrowed_as_counter)
            mir_note_narrowed_for_counter();
    }
    g_ptr_array_dim_count = 0;
    g_ptr_array_elem_size = 0;

    if (capturing && r->vla_pending) {
        /* A variable inner dimension already errored during the declarator
         * parse; only a variable outer dimension with constant inner
         * dimensions reaches here. */
        if (r->freshly_allocated)
            capture_vla_alloc(s, &r->vla_bound);
        g_vla_pending = 0;
    }
    return s;
}

/* The symbol a lookup at AST-build time sees for a resolved declarator: the
 * fields decl_install_local / decl_install_static set that the build-time
 * look-aheads read, without a frame slot, a name in locals[] or any counter
 * (offset stays 0; the VLA size slot is not allocated). is_view marks it so a
 * consumer that needs a frame slot (mir_object_eligible, the aggregate call
 * destination) never takes the zero offset for a real one. */
void decl_fill_sym_view(struct Sym *s, const struct LocalDeclResult *r)
{
    int i;
    int is_array = r->arrlen != 0 || r->dim_count > 0;

    memset(s, 0, sizeof(*s));
    s->is_view = 1;
    s->s3p1_pos = r->s3p1_pos;
    snprintf(s->name, sizeof(s->name), "%s", r->source_name);
    s->type = r->type;
    s->size = r->bytes;
    s->storage = SC_LOCAL;
    s->decl_pos = r->end_pos;
    s->init_over_byte = r->init_over_byte;
    if (r->is_const_folded) {
        s->is_const_value = 1;
        s->const_value = r->const_value;
        s->size = 0;
        return;
    }
    copy_funcptr_prototype_snapshot_to_sym(s, r->direct_funcptr, &r->funcptr);
    s->ctype = r->ctype;
    s->is_volatile = r->is_volatile;
    s->pointee_is_volatile = r->pointee_is_volatile;
    s->pointee_volatile_mask = r->pointee_volatile_mask;
    if (r->backing_name[0]) {
        s->storage = SC_GLOBAL;
        s->size = r->bytes;
    } else if (r->is_extern) {
        struct Sym *global = find_global(r->source_name);

        s->storage = global != NULL ? global->storage : SC_EXTERN;
        snprintf(s->link_name, sizeof(s->link_name), "%s", r->source_name);
    } else {
        s->is_register = r->is_register;
        s->is_narrowed_for_counter = r->narrowed_as_counter;
    }
    if (is_array) {
        s->is_array = 1;
        s->array_len = r->arrlen;
        if (r->backing_name[0] && r->arrlen <= 0)
            s->array_len = 0;
        s->elem_size = r->elem_stride ? r->elem_stride : type_size(r->type);
        if (s->elem_size <= 0) s->elem_size = 2;
        s->dim_count = r->dim_count;
        for (i = 0; i < MAX_ARRAY_DIMS; ++i)
            s->dims[i] = (i < r->dim_count) ? r->dims[i] : 0;
        if (r->vla_pending && !r->backing_name[0]) {
            s->is_vla = 1;
            s->array_len = 0;
            if (s->elem_size <= 0) s->elem_size = 1;
        }
    } else if (r->ptr_dim_count > 0) {
        s->elem_size = r->ptr_elem_size;
        s->dim_count = r->ptr_dim_count;
        for (i = 0; i < MAX_ARRAY_DIMS; ++i)
            s->dims[i] = (i < r->ptr_dim_count) ? r->ptr_dims[i] : 0;
    }
}

/* No initializer and never referenced again in this scope (r->pruned, decided
 * by resolve): the symbol was just appended as the last local, so pop it and
 * its frame space. Only a freshly allocated symbol is ever marked (an existing
 * one, from the redefinition recovery path, is unrelated to `bytes`/nlocals;
 * a folded const has no slot). A VLA is never pruned (side-effecting stack
 * allocation, hidden slots recorded in MIR). A block-scope extern reserved no
 * frame space. */
void decl_prune_unreferenced_local(const struct LocalDeclResult *r)
{
    if (!r->pruned)
        return;
    g_frame.nlocals--;
    if (!r->is_extern)
        g_frame.local_size -= r->bytes;
}

/* Create the backing global and the local alias of a function-scope static. */
void decl_install_static(struct LocalDeclResult *r)
{
    struct Sym *g;
    struct Sym *l = r->existing;
    int is_array = r->arrlen != 0 || r->dim_count > 0;
    int i;

    g = add_global(r->backing_name, r->type, SC_GLOBAL);
    copy_funcptr_prototype_snapshot_to_sym(g, r->direct_funcptr, &r->funcptr);
    g->ctype = r->ctype;
    g->is_defined = 1;
    g->needs_extrn = 0;
    g->is_static = 1;
    g->is_volatile = r->is_volatile;
    g->pointee_is_volatile = r->pointee_is_volatile;
    g->pointee_volatile_mask = r->pointee_volatile_mask;
    g->size = r->bytes;
    if (is_array) {
        g->is_array = 1;
        g->array_len = r->arrlen > 0 ? r->arrlen : 0;
        g->elem_size = r->elem_stride ? r->elem_stride : type_size(r->type);
        if (g->elem_size <= 0) g->elem_size = 2;
        g->dim_count = r->dim_count;
        for (i = 0; i < MAX_ARRAY_DIMS; ++i)
            g->dims[i] = (i < r->dim_count) ? r->dims[i] : 0;
    } else if (r->ptr_dim_count > 0) {
        g->elem_size = r->ptr_elem_size;
        g->dim_count = r->ptr_dim_count;
        for (i = 0; i < MAX_ARRAY_DIMS; ++i)
            g->dims[i] = (i < r->ptr_dim_count) ? r->ptr_dims[i] : 0;
    }

    if (!l) {
        l = add_local_known(r->name, r->type, SC_GLOBAL, 0, r->bytes);
        l->s3p1_pos = r->s3p1_pos;
        l->ctype = r->ctype;
        copy_funcptr_prototype_snapshot_to_sym(l, r->direct_funcptr, &r->funcptr);
        l->is_volatile = r->is_volatile;
        l->pointee_is_volatile = r->pointee_is_volatile;
        l->pointee_volatile_mask = r->pointee_volatile_mask;
        strncpy(l->link_name, r->backing_name, sizeof(l->link_name) - 1);
        l->link_name[sizeof(l->link_name) - 1] = 0;
        if (is_array) {
            l->is_array = 1;
            l->array_len = r->arrlen > 0 ? r->arrlen : 0;
        }
        if (g->dim_count > 0) {
            l->elem_size = g->elem_size;
            l->dim_count = g->dim_count;
            memcpy(l->dims, g->dims, sizeof(l->dims));
        }
    }
    r->global = g;
}

/* After parse_global_init_list: `static char name[] = "..."` inferred the real
 * storage size; mirror it back into the local alias used inside the function,
 * then note the alias in MIR. */
void decl_finish_static(const struct LocalDeclResult *r)
{
    struct Sym *g = r->global;
    struct Sym *l = find_local_decl(r->name);

    if (l && g->is_array && l->is_array) {
        l->size = g->size;
        l->array_len = g->array_len;
        l->elem_size = g->elem_size;
        l->dim_count = g->dim_count;
        memcpy(l->dims, g->dims, sizeof(l->dims));
    }
    if (l != NULL) {
        mir_note_declared_symbol(l);
        mir_note_declared_alias(r->source_name, l);
    }
}
