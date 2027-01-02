/**
 * @file dcc_global_init.c
 * @brief Records file-scope object initializers for later data emission.
 *
 * @par Role
 * Parses scalar, array, struct/union, bitfield, string, compound-literal, and
 * designated initializers into each symbol's byte-and-relocation image,
 * including padding, overwrites, inferred array bounds, and host-float
 * constant arithmetic.
 *
 * @par Key entry points
 * parse_global_init_list(),
 * parse_global_init_array(), parse_global_init_struct(),
 * parse_global_init_atom(), and append_global_init().
 *
 * @par Boundary
 * dcc_data.c serializes the recorded image, while dcc_decl.c handles automatic
 * objects. This module records data and emits no function body.
 */
#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_ast_internal.h"

static void parse_global_init_type_at(struct Sym *s, int type, int size, int baseoff);
static void parse_global_init_array_at(struct Sym *s, int elem_type, int count, int elem_size, int baseoff);
static void parse_global_init_field_array_at(struct Sym *s, struct FieldDef *fd, int level, int baseoff);
static void parse_global_init_struct_at(struct Sym *s, int type, int baseoff);

static int parse_float_static_init(unsigned long *bits)
{
    LexState saved;
    struct AstArena arena;
    struct AstNode *expr;
    float value;
    int ok;
    int depth;
    int tokens;
    int saved_long;
    int saved_unsigned;
    union { float f; unsigned char b[4]; } u;

    /* Preserve every existing compact initializer, including automatic ones.
     * Only static-storage callers may try the wider constant-expression path. */
    saved = lex_save();
    saved_long = g_tok_long_suffix;
    saved_unsigned = g_tok_unsigned_suffix;
    if (parse_float_init_literal(bits))
        return 1;
    lex_restore(&saved);
    g_tok_long_suffix = saved_long;
    g_tok_unsigned_suffix = saved_unsigned;
    depth = 0;
    tokens = 0;
    ok = 1;
    while (depth != 0 || (g_lex.tok.kind != ';' &&
           g_lex.tok.kind != ',' && g_lex.tok.kind != '}')) {
        if (++tokens > 4096 || g_lex.tok.kind == TOK_EOF ||
            g_lex.tok.kind == ';' || g_lex.tok.kind == '}') {
            ok = 0;
            break;
        }
        if (g_lex.tok.kind == '(' && ++depth > 64) {
            ok = 0;
            break;
        }
        if (g_lex.tok.kind == ')' && --depth < 0) {
            ok = 0;
            break;
        }
        next_token();
    }
    lex_restore(&saved);
    g_tok_long_suffix = saved_long;
    g_tok_unsigned_suffix = saved_unsigned;
    if (!ok)
        return 0;
    ast_arena_init(&arena);
    expr = ast_build_assign_expr(&arena);
    ok = ast_const_float_fold(expr, &value) &&
         (g_lex.tok.kind == ';' || g_lex.tok.kind == ',' || g_lex.tok.kind == '}');
    if (ok) {
        u.f = value;
        *bits = ((unsigned long)u.b[0]) |
                ((unsigned long)u.b[1] << 8) |
                ((unsigned long)u.b[2] << 16) |
                ((unsigned long)u.b[3] << 24);
    } else {
        lex_restore(&saved);
        g_tok_long_suffix = saved_long;
        g_tok_unsigned_suffix = saved_unsigned;
    }
    ast_arena_reset(&arena);
    if (arena.nblocks > 0)
        free(arena.blocks[0]);
    free(arena.blocks);
    return ok;
}

static int global_compound_literal_seq;

static int parse_global_compound_literal_address(char *label, int labelsz,
                                                 int address_of)
{
    int type;
    int size;
    int dims[MAX_ARRAY_DIMS];
    int dim_count;
    char name[64];
    struct Sym *lit;
    LexState saved;
    int saved_long;
    int saved_unsigned;

    if (g_lex.tok.kind != '(' || !paren_starts_cast())
        return 0;

    saved = lex_save();
    saved_long = g_tok_long_suffix;
    saved_unsigned = g_tok_unsigned_suffix;
    next_token();
    dim_count = parse_type_name_dimensions(&type, &size, dims);
    expect(')');

    if (g_lex.tok.kind != '{' && address_of) {
        error_here("compound literal initializer expected");
        if (label && labelsz > 1)
            strcpy(label, "0");
        return 1;
    }
    if (g_lex.tok.kind != '{' || (!address_of && dim_count == 0)) {
        lex_restore(&saved);
        g_tok_long_suffix = saved_long;
        g_tok_unsigned_suffix = saved_unsigned;
        return 0;
    }

    compound_literal_open_dimension(type, &size, dims, dim_count);
    sprintf(name, "__clit%d", global_compound_literal_seq++);
    lit = add_global(name, type, SC_GLOBAL);
    lit->is_defined = 1;
    lit->is_static = 1;
    lit->needs_extrn = 0;
    lit->has_init = 1;
    lit->init_count = 0;
    lit->init_used = 0;
    lit->size = size;
    if (dim_count > 0) {
        struct FieldDef array = {0};
        array.elem_type = type;
        array.elem_size = type_size(type);
        array.dim_count = dim_count;
        memcpy(array.dims, dims, dim_count * sizeof(*dims));
        lit->is_array = 1;
        lit->array_len = dims[0];
        lit->elem_size = size / dims[0];
        lit->dim_count = dim_count;
        memcpy(lit->dims, dims, dim_count * sizeof(*dims));
        parse_global_init_field_array_at(lit, &array, 0, 0);
    } else {
        parse_global_init_type_at(lit, type, size, 0);
    }

    if (label && labelsz > 0) {
        strncpy(label, name, labelsz - 1);
        label[labelsz - 1] = 0;
    }
    return 1;
}

static int parse_global_addr_suffix(int base_type, struct Sym *base_sym,
                                    long *offset)
{
    int cur_type;
    int index_count;
    long idx;

    cur_type = base_type;
    index_count = 0;
    while (g_lex.tok.kind == '[' || g_lex.tok.kind == '.' || g_lex.tok.kind == TOK_ARROW) {
        if (g_lex.tok.kind == '[') {
            int elem_size;
            next_token();
            idx = parse_typed_const_long_expr();
            expect(']');
            if (base_sym != NULL && base_sym->is_array)
                elem_size = sym_array_index_elem_size(base_sym, index_count);
            else if (base_sym != NULL && base_sym->dim_count > 0)
                elem_size = sym_pointer_array_index_elem_size(base_sym,
                                                               cur_type,
                                                               index_count);
            else
                elem_size = type_size(cur_type);
            if (elem_size <= 0) elem_size = 2;
            *offset += idx * elem_size;
            ++index_count;
            continue;
        }
        if (g_lex.tok.kind == TOK_ARROW)
            cur_type = type_decay_ptr(cur_type);
        next_token();
        if (g_lex.tok.kind != TOK_ID) {
            error_here("field name expected in address initializer");
            return 0;
        }
        {
            int sid;
            struct FieldDef *fd;
            sid = type_struct_id(cur_type);
            fd = find_field_def(sid, g_lex.tok.text);
            if (fd == NULL) {
                error_here("unknown field in address initializer");
                return 0;
            }
            *offset += fd->offset;
            cur_type = fd->type;
        }
        next_token();
    }
    return 1;
}

static int parse_global_cast_null_member_address(long *val)
{
    int base_type;
    long offset;

    if (g_lex.tok.kind != '(')
        return 0;
    next_token();
    if (g_lex.tok.kind != '(')
        return 0;
    next_token();
    if (!starts_type())
        return 0;
    base_type = parse_type();
    expect(')');
    if (g_lex.tok.kind != TOK_NUM || g_lex.tok.val != 0)
        return 0;
    next_token();
    expect(')');
    if (g_lex.tok.kind != TOK_ARROW)
        return 0;
    offset = 0;
    if (!parse_global_addr_suffix(base_type, NULL, &offset))
        return 0;
    *val = offset;
    return 1;
}

static int parse_global_symbol_member_address(char *label, int labelsz)
{
    struct Sym *ls;
    const char *lname;
    long offset;
    int base_type;

    if (g_lex.tok.kind != TOK_ID)
        return 0;
    ls = find_sym(g_lex.tok.text);
    lname = ls ? sym_asm_name(ls) : g_lex.tok.text;
    base_type = ls ? ls->type : TYPE_INT;
    if (ls && ls->is_array)
        base_type = ls->type;
    next_token();

    offset = 0;
    if (!parse_global_addr_suffix(base_type, ls, &offset))
        return 0;

    if (label && labelsz > 0) {
        const char *aname = asm_name_for(lname);
        if (offset == 0) {
            strncpy(label, lname, (size_t)labelsz - 1);
        } else {
            char tmp[64];
            sprintf(tmp, "%s+%ld", aname, offset);
            strncpy(label, tmp, (size_t)labelsz - 1);
        }
        label[labelsz - 1] = 0;
    }
    return 1;
}

/* Parse `&1[a]` and `&(1 + 1)[a]`, the subscript written the other way round:
 * the same symbol plus scaled-offset address constant as `&a[1]`. */
static int parse_global_reversed_element_address(char *label, int labelsz)
{
    LexState saved;
    struct Sym *ls;
    const char *lname;
    long index;
    long offset;
    int elem_size;
    int depth;

    saved = lex_save();
    if (g_lex.tok.kind == TOK_NUM || g_lex.tok.kind == TOK_CHAR) {
        next_token();
    } else if (g_lex.tok.kind == '(') {
        depth = 0;
        do {
            if (g_lex.tok.kind == '(')
                ++depth;
            else if (g_lex.tok.kind == ')')
                --depth;
            else if (g_lex.tok.kind == TOK_EOF || g_lex.tok.kind == ';')
                break;
            next_token();
        } while (depth > 0);
        if (depth != 0) {
            lex_restore(&saved);
            return 0;
        }
    } else {
        return 0;
    }
    if (g_lex.tok.kind != '[') {
        lex_restore(&saved);
        return 0;
    }
    next_token();
    if (g_lex.tok.kind != TOK_ID) {
        lex_restore(&saved);
        return 0;
    }
    next_token();
    if (g_lex.tok.kind != ']') {
        lex_restore(&saved);
        return 0;
    }
    lex_restore(&saved);

    index = parse_typed_const_long_expr();
    expect('[');
    ls = find_sym(g_lex.tok.text);
    lname = ls ? sym_asm_name(ls) : g_lex.tok.text;
    elem_size = 2;
    if (ls != NULL)
        elem_size = ls->is_array ? sym_array_index_elem_size(ls, 0)
                                 : type_size(type_decay_ptr(ls->type));
    if (elem_size <= 0)
        elem_size = 2;
    next_token();
    expect(']');
    offset = index * elem_size;
    if (label != NULL && labelsz > 0) {
        if (offset == 0)
            snprintf(label, (size_t)labelsz, "%s", lname);
        else
            snprintf(label, (size_t)labelsz, "%s%+ld", asm_name_for(lname), offset);
    }
    return 1;
}

/* Parse the address of an element of a string literal, with optional grouping:
 *
 *     &"text"[1]
 *     &("text"[1])
 *
 * A string literal already has a relocatable S<n> label in the global data
 * stream.  Taking the address of one of its constant-index elements therefore
 * differs only by a byte offset (or a two-byte offset for a wide literal). */
static int parse_global_string_element_address(char *label, int labelsz)
{
    LexState saved;
    char *lit;
    long index;
    long offset;
    int grouping;
    int is_wide;
    int litlen;
    int sid;

    saved = lex_save();
    grouping = 0;
    while (g_lex.tok.kind == '(') {
        next_token();
        ++grouping;
    }
    if (g_lex.tok.kind != TOK_STR && g_lex.tok.kind != TOK_WSTR) {
        lex_restore(&saved);
        return 0;
    }

    lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
    if (g_lex.tok.kind != '[') {
        free(lit);
        lex_restore(&saved);
        return 0;
    }
    next_token();
    index = parse_typed_const_long_expr();
    expect(']');
    while (grouping-- > 0)
        expect(')');

    sid = add_string_ex(lit, litlen, is_wide);
    free(lit);
    offset = index * (is_wide ? 2L : 1L);
    if (label != NULL && labelsz > 0) {
        if (offset == 0)
            snprintf(label, (size_t)labelsz, "S%d", sid);
        else
            snprintf(label, (size_t)labelsz, "S%d%+ld", sid, offset);
    }
    return 1;
}

/* Parse a grouped address whose base uses pointer arithmetic before a member
 * suffix, for example `&((items + 1)->field)`.  This is still a link-time
 * address constant: symbol + scaled element offset + field offset. */
static int parse_global_grouped_symbol_member_address(char *label, int labelsz)
{
    LexState saved;
    struct Sym *symbol;
    const char *name;
    long offset;
    int base_type;
    int grouping;

    if (g_lex.tok.kind != '(')
        return 0;
    saved = lex_save();
    grouping = 0;
    while (g_lex.tok.kind == '(') {
        next_token();
        ++grouping;
    }
    if (g_lex.tok.kind != TOK_ID ||
        (symbol = find_sym(g_lex.tok.text)) == NULL) {
        lex_restore(&saved);
        return 0;
    }
    name = sym_asm_name(symbol);
    base_type = symbol->type;
    next_token();
    offset = 0;

    if (g_lex.tok.kind == '+' || g_lex.tok.kind == '-') {
        int negative = g_lex.tok.kind == '-';
        int element_type = base_type;
        int element_size;
        long delta;

        next_token();
        delta = parse_typed_const_long_expr();
        if (!symbol->is_array && type_ptr_depth(element_type) > 0)
            element_type = type_decay_ptr(element_type);
        element_size = type_size(element_type);
        if (element_size <= 0)
            element_size = 1;
        offset = delta * element_size;
        if (negative)
            offset = -offset;
    }

    /* Parentheses around the pointer-arithmetic base close before `->`; the
     * outer grouping around the complete member expression closes after it. */
    while (grouping > 0 && g_lex.tok.kind == ')') {
        next_token();
        --grouping;
        if (g_lex.tok.kind == TOK_ARROW || g_lex.tok.kind == '.')
            break;
    }
    if (g_lex.tok.kind != TOK_ARROW && g_lex.tok.kind != '.') {
        lex_restore(&saved);
        return 0;
    }
    if (!parse_global_addr_suffix(type_add_ptr(base_type), NULL, &offset)) {
        lex_restore(&saved);
        return 0;
    }
    while (grouping-- > 0) {
        if (g_lex.tok.kind != ')') {
            lex_restore(&saved);
            return 0;
        }
        next_token();
    }

    if (label != NULL && labelsz > 0) {
        if (offset == 0)
            snprintf(label, (size_t)labelsz, "%s", name);
        else
            snprintf(label, (size_t)labelsz, "%s%+ld",
                     asm_name_for(name), offset);
    }
    return 1;
}

/* Parse a relocatable symbol address hidden behind optional grouping and
 * pointer casts, for example `(char *)(buf + 1)`, `(char *)buf + 1`, or
 * `((char *)buf + 1)`.  The ordinary constant-expression parser cannot fold a
 * symbol, and treating every leading '(' as numeric used to desynchronise the
 * lexer on these standard address constants. */
static int parse_global_grouped_symbol_address(char *label, int labelsz)
{
    LexState saved;
    struct Sym *symbol;
    const char *name;
    long offset;
    int grouping = 0;
    int saw_wrapper = 0;
    int base_type;

    if (g_lex.tok.kind != '(')
        return 0;
    saved = lex_save();
    while (g_lex.tok.kind == '(') {
        if (paren_starts_cast()) {
            int cast_type;
            int cast_size;

            next_token();
            parse_type_name_decl(&cast_type, &cast_size);
            if (g_lex.tok.kind != ')' || type_ptr_depth(cast_type) <= 0) {
                lex_restore(&saved);
                return 0;
            }
            next_token();
            saw_wrapper = 1;
        } else {
            next_token();
            ++grouping;
            saw_wrapper = 1;
        }
    }
    if (!saw_wrapper || g_lex.tok.kind != TOK_ID ||
        find_enum_const(g_lex.tok.text) >= 0) {
        lex_restore(&saved);
        return 0;
    }
    symbol = find_sym(g_lex.tok.text);
    name = symbol != NULL ? sym_asm_name(symbol) : g_lex.tok.text;
    base_type = symbol != NULL ? symbol->type : TYPE_CHAR;
    next_token();
    offset = 0;
    if (g_lex.tok.kind == '+' || g_lex.tok.kind == '-') {
        int negative = g_lex.tok.kind == '-';
        int element_size;

        next_token();
        if (g_lex.tok.kind != TOK_NUM) {
            lex_restore(&saved);
            return 0;
        }
        element_size = type_size(base_type);
        if (element_size <= 0)
            element_size = 1;
        offset = g_lex.tok.val * element_size;
        if (negative)
            offset = -offset;
        next_token();
    }
    while (grouping-- > 0) {
        if (g_lex.tok.kind != ')') {
            lex_restore(&saved);
            return 0;
        }
        next_token();
    }
    if (label != NULL && labelsz > 0) {
        const char *asm_name = asm_name_for(name);
        if (offset == 0)
            snprintf(label, (size_t)labelsz, "%s", name);
        else
            snprintf(label, (size_t)labelsz, "%s%+ld", asm_name, offset);
    }
    return 1;
}

/* The address constant that an expression over rows folds to. */
struct RowAddress {
    struct Sym *sym;
    long offset;
    int rows;       /* the expression goes through a row */
};

static int row_address_of(const struct AstNode *n, struct RowAddress *r);

/* Adds INDEX steps of the pointer or array P. */
static int row_address_step(const struct AstNode *p, const struct AstNode *index, int sign,
                            struct RowAddress *r)
{
    long count;
    int stride = ast_row_stride(p);

    if (stride <= 0)
        stride = type_index_elem_size(ast_expr_type_for_sizeof(p));
    if (stride <= 0 || !ast_const_scalar_fold(index, &count))
        return 0;
    r->offset += sign * count * stride;
    return 1;
}

/* The value of a pointer expression, or the address an array decays to. */
static int row_address_value(const struct AstNode *n, struct RowAddress *r)
{
    if (n == NULL)
        return 0;
    if (ast_row_ndims(n) > 1 || ast_row_is_pointer(n))
        r->rows = 1;
    if (ast_row_is_object(n))
        return row_address_of(n, r);
    if (n->kind == AST_CAST)
        return type_ptr_depth(n->type) > 0 && row_address_value(n->a, r);
    if (n->kind == AST_UNARY && n->op == '&')
        return row_address_of(n->a, r);
    if (n->kind == AST_BINARY && (n->op == '+' || n->op == '-')) {
        struct RowAddress start = *r;

        if (row_address_value(n->a, r))
            return row_address_step(n->a, n->b, n->op == '-' ? -1 : 1, r);
        *r = start;
        return n->op == '+' && row_address_value(n->b, r) && row_address_step(n->b, n->a, 1, r);
    }
    return 0;
}

/* The address of an object. */
static int row_address_of(const struct AstNode *n, struct RowAddress *r)
{
    if (n == NULL)
        return 0;
    if (ast_row_ndims(n) > 1)
        r->rows = 1;
    if (n->kind == AST_IDENT) {
        r->sym = n->sym != NULL ? n->sym : ast_ident_symbol(n);
        return r->sym != NULL && !r->sym->is_const_value && !r->sym->is_vla &&
               (r->sym->storage == SC_GLOBAL || r->sym->storage == SC_EXTERN || r->sym->is_static);
    }
    if (n->kind == AST_MEMBER) {
        const struct FieldDef *field = ast_member_field_for_sizeof(n);

        if (field == NULL || field->bit_width > 0 ||
            !(n->op == '.' ? row_address_of(n->a, r) : row_address_value(n->a, r)))
            return 0;
        r->offset += field->offset;
        return 1;
    }
    if (n->kind == AST_INDEX)
        return row_address_value(n->a, r) && row_address_step(n->a, n->b, 1, r);
    return n->kind == AST_UNARY && n->op == '*' && row_address_value(n->a, r);
}

/* Whether the initializer up to the next separator names an object, and so
 * may be an address that steps over rows. Strings and braces are not. */
static int initializer_names_object(void)
{
    int depth = 0;
    int found = 0;

    for (;; next_token()) {
        int kind = g_lex.tok.kind;

        if (kind == TOK_EOF || kind == TOK_STR || kind == TOK_WSTR || kind == '{')
            return 0;
        if (depth == 0 && (kind == ',' || kind == ';' || kind == '}'))
            return found;
        if (kind == '(' || kind == '[')
            ++depth;
        else if (kind == ')' || kind == ']')
            --depth;
        else if (kind == TOK_ID && !found) {
            const struct Sym *s = find_sym(g_lex.tok.text);

            found = s != NULL && s->storage != SC_FUNC;
        }
    }
}

/* `a + 1`, `(row *)a + 1`, `&s.m[1]`: an address constant whose steps are rows.
 * Leaves every other initializer to the token parsers below. */
static int parse_global_row_address(char *label, int labelsz)
{
    static struct AstArena arena;
    LexState start;
    struct RowAddress r = {0};
    struct AstNode *n = NULL;
    int long_suffix = g_tok_long_suffix;
    int unsigned_suffix = g_tok_unsigned_suffix;
    int found;

    if (label == NULL ||
        (g_lex.tok.kind != '(' && g_lex.tok.kind != '&' && g_lex.tok.kind != '*' &&
         g_lex.tok.kind != TOK_ID && g_lex.tok.kind != TOK_NUM))
        return 0;
    start = lex_save();
    ++asm_suppress_depth;
    found = initializer_names_object();
    lex_restore(&start);
    if (found)
        n = ast_build_assign_expr(&arena);
    found = n != NULL && (g_lex.tok.kind == ',' || g_lex.tok.kind == ';' || g_lex.tok.kind == '}') &&
            row_address_value(n, &r) && r.rows;
    --asm_suppress_depth;
    ast_arena_reset(&arena);
    if (!found) {
        lex_restore(&start);
        g_tok_long_suffix = long_suffix;
        g_tok_unsigned_suffix = unsigned_suffix;
        return 0;
    }
    if (r.offset == 0)
        snprintf(label, (size_t)labelsz, "%s", sym_asm_name(r.sym));
    else
        snprintf(label, (size_t)labelsz, "%s%+ld", asm_name_for(sym_asm_name(r.sym)), r.offset);
    return 1;
}

int parse_global_init_atom(long *val, char *label, int labelsz)
{
    int sign;

    sign = 1;

    if (parse_global_row_address(label, labelsz))
        return 2;

    /*
     * A pointer cast of an address, e.g. `(char *) "Plain"` or
     * `(void *)&("X"[0])`, names a relocation, not an arithmetic constant - the
     * constant-expression evaluator the numeric branch below uses only folds
     * numeric casts, and silently desyncs the lexer on a string operand
     * (DCC-E1102 "expected ';'" at the string, immediately followed by
     * DCC-E1101).  Detect this one shape up front and consume just the cast,
     * so control falls through to the ordinary string/address handling below
     * as if the cast were never there - it only changes the static type, not
     * which label the initializer resolves to.
     */
    if (g_lex.tok.kind == '(' && paren_starts_cast()) {
        LexState _ls = lex_save();
        int cast_type;
        int cast_size;

        next_token();
        parse_type_name_decl(&cast_type, &cast_size);
        expect(')');
        if (g_lex.tok.kind == '{') {
            lex_restore(&_ls);
            if (parse_global_compound_literal_address(label, labelsz, 0))
                return 2;
            /* A scalar compound literal's value is not an address. */
        }
        if (!(type_ptr_depth(cast_type) > 0 &&
              (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR ||
               g_lex.tok.kind == '&')))
            lex_restore(&_ls);
    }

    if (parse_global_grouped_symbol_address(label, labelsz))
        return 2;

    /*
     * Numeric scalar initializers may be full C constant expressions, not just
     * a single token.  This handles forms used by lzpack such as:
     *
     *     static long s_win_start = (MAXDIST * 2);
     *
     * and array bounds using parenthesized macro expressions.
     */
    if (g_lex.tok.kind == TOK_NUM || g_lex.tok.kind == TOK_CHARLIT ||
        g_lex.tok.kind == '-' || g_lex.tok.kind == '+' || g_lex.tok.kind == '~' ||
        g_lex.tok.kind == '!' || g_lex.tok.kind == '(' ||
        g_lex.tok.kind == TOK_SIZEOF) {
        val[0] = parse_typed_const_expr_long();
        if (label) label[0] = 0;
        return 1;
    }

    if (sign != 1) {
        error_here("numeric constant expected after sign");
        return 0;
    }

    if (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR) {
        int sid;

        {
            char *lit;
            int is_wide;
            int litlen;
            lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
            sid = add_string_ex(lit, litlen, is_wide);
            free(lit);
        }
        if (label && labelsz > 0)
            sprintf(label, "S%d", sid);
        return 2;       /* symbolic address */
    }

    if (g_lex.tok.kind == TOK_ID) {
        /* An enumerator is an integer constant, not an address-bearing
         * external symbol.  Let the constant-expression parser consume the
         * whole expression so global initializers such as:
         *     enum E e = BLUE;
         *     int a[] = { RED, GREEN + 1 };
         * emit numeric data instead of dw _BLUE / dw _RED.
         */
        if (find_enum_const(g_lex.tok.text) >= 0) {
            val[0] = parse_typed_const_expr_long();
            if (label) label[0] = 0;
            return 1;
        }

        {
            struct Sym *ls;
            const char *lname;
            ls = find_sym(g_lex.tok.text);
            /* A bare name is an address constant only when it decays to an
             * address: an array or a function. A scalar's value is not a
             * constant, and emitting its label stored its address instead
             * (`int x = y;` became `dw _y`, `y + 1` became `dw _y+2`). An
             * unknown name followed by '(' is a failed macro call, `F(1;`,
             * already reported where the call failed. */
            if (ls == NULL || (ls->storage != SC_FUNC && !ls->is_array)) {
                LexState after = lex_save();
                int call;

                next_token();
                call = g_lex.tok.kind == '(';
                lex_restore(&after);
                if (ls != NULL) {
                    error_here("constant initializer expected");
                    next_token();
                    return 0;
                }
                if (!call) {
                    char msg[128];

                    snprintf(msg, sizeof(msg), "use of undeclared identifier '%.63s'",
                             g_lex.tok.text);
                    error_here(msg);
                    next_token();
                    return 0;
                }
            }
            /* A global initializer that names a function (e.g. a function-
             * pointer table) is a real reference: this bypasses the normal
             * runtime expression codegen entirely, so it must mark the
             * function needed itself rather than relying on the ast_gen_expr
             * SC_FUNC hook. */
            if (ls != NULL && ls->storage == SC_FUNC && ls->is_static)
                ls->deferred_body_needed = 1;
            lname = ls ? sym_asm_name(ls) : g_lex.tok.text;
            if (label && labelsz > 0) {
                strncpy(label, lname, labelsz - 1);
                label[labelsz - 1] = 0;
            }
            next_token();

            /* pointer +/- constant: e.g. buf - 0x4000
             * Emit as a raw asm arithmetic expression so M80 can relocate it. */
            if (label && (g_lex.tok.kind == '-' || g_lex.tok.kind == '+')) {
                int neg = (g_lex.tok.kind == '-');
                long delta;
                int element_size = 1;

                next_token();
                delta = parse_typed_const_expr_long();
                if (ls != NULL) {
                    int element_type = ls->type;

                    if (!ls->is_array && type_ptr_depth(element_type) > 0)
                        element_type = type_decay_ptr(element_type);
                    element_size = type_size(element_type);
                    if (element_size <= 0)
                        element_size = 1;
                }
                delta *= element_size;
                if (neg) delta = -delta;
                snprintf(label, (size_t)labelsz, delta >= 0 ? "%s+%ld" : "%s%ld",
                         asm_name_for(lname), delta);
            }
        }
        return 2;       /* symbolic address */
    }

    if (g_lex.tok.kind == '&') {
        next_token();
        {
            LexState _ls = lex_save();
            if (parse_global_cast_null_member_address(val)) {
                if (label) label[0] = 0;
                return 1;
            }
            lex_restore(&_ls);
        }
        if (parse_global_compound_literal_address(label, labelsz, 1))
            return 2;
        if (parse_global_string_element_address(label, labelsz))
            return 2;
        if (parse_global_reversed_element_address(label, labelsz))
            return 2;
        if (parse_global_grouped_symbol_member_address(label, labelsz))
            return 2;
        if (parse_global_symbol_member_address(label, labelsz))
            return 2;
        if (g_lex.tok.kind == TOK_ID) {
            if (label && labelsz > 0) {
                struct Sym *ls;
                const char *lname;
                ls = find_sym(g_lex.tok.text);
                lname = ls ? sym_asm_name(ls) : g_lex.tok.text;
                strncpy(label, lname, labelsz - 1);
                label[labelsz - 1] = 0;
            }
            next_token();
            return 2;   /* symbolic address */
        }
        error_here("identifier expected after & in initializer");
        if (g_lex.tok.kind != ',' && g_lex.tok.kind != ';' && g_lex.tok.kind != '}')
            next_token();
        return 0;
    }

    error_here("constant initializer expected");
    if (g_lex.tok.kind != ',' && g_lex.tok.kind != ';' && g_lex.tok.kind != '}')
        next_token();
    return 0;
}



static void grow_init_cap(struct Sym *s, int need)
{
    int newcap;
    if (need <= s->init_cap) return;
    newcap = s->init_cap ? s->init_cap * 2 : 16;
    while (newcap < need) newcap *= 2;
    s->init_labels = (char (*)[64])realloc(s->init_labels, (size_t)newcap * sizeof(s->init_labels[0]));
    s->init_sizes  = (int *)realloc(s->init_sizes,  (size_t)newcap * sizeof(s->init_sizes[0]));
    if (!s->init_labels || !s->init_sizes) fatal("out of memory for initializer");
    s->init_cap = newcap;
}

void append_global_init(struct Sym *s, const char *label, long v, int bytes, int is_label)
{
    grow_init_cap(s, s->init_count + 1);
    if (bytes <= 0) bytes = 2;
    if (is_label) {
        strncpy(s->init_labels[s->init_count], label, sizeof(s->init_labels[0]));
        s->init_labels[s->init_count][sizeof(s->init_labels[0]) - 1] = '\0';
    } else {
        sprintf(s->init_labels[s->init_count], "%lu", (unsigned long)v);
    }
    s->init_sizes[s->init_count] = bytes;
    s->init_count++;
    s->init_used += bytes;
}

static int global_init_used_bytes(struct Sym *s)
{
    int i;
    int used;

    used = 0;
    for (i = 0; i < s->init_count; ++i)
        used += s->init_sizes[i] ? s->init_sizes[i] : 2;
    return used;
}

static int global_init_entry_at_offset(struct Sym *s, int off, int *startp)
{
    int i;
    int cur;
    int sz;

    cur = 0;
    for (i = 0; i < s->init_count; ++i) {
        sz = s->init_sizes[i] ? s->init_sizes[i] : 2;
        if (cur == off) {
            if (startp) startp[0] = cur;
            return i;
        }
        if (off > cur && off < cur + sz) {
            if (startp) startp[0] = cur;
            return -2;
        }
        cur += sz;
    }

    if (cur == off) {
        if (startp) startp[0] = cur;
        return s->init_count;
    }

    if (startp) startp[0] = cur;
    return -1;
}

static void global_init_pad_to_offset(struct Sym *s, int off)
{
    while (global_init_used_bytes(s) < off)
        append_global_init(s, NULL, 0, 1, 0);
}

static void global_init_write_byte_at(struct Sym *s, int off, unsigned int v)
{
    int idx;
    int start;

    if (off < 0) {
        error_here("negative initializer offset");
        return;
    }

    global_init_pad_to_offset(s, off);
    idx = global_init_entry_at_offset(s, off, &start);
    if (idx == s->init_count) {
        append_global_init(s, NULL, (long)(v & 255U), 1, 0);
        return;
    }

    if (idx < 0 || s->init_sizes[idx] != 1) {
        error_here("initializer designator overlaps address constant");
        return;
    }

    sprintf(s->init_labels[idx], "%u", v & 255U);
    s->init_sizes[idx] = 1;
}

static void global_init_insert_entry_at(struct Sym *s, int idx, const char *label, long v, int bytes, int is_label)
{
    grow_init_cap(s, s->init_count + 1);
    if (idx < s->init_count) {
        memmove(&s->init_labels[idx + 1], &s->init_labels[idx],
                (size_t)(s->init_count - idx) * sizeof(s->init_labels[0]));
        memmove(&s->init_sizes[idx + 1], &s->init_sizes[idx],
                (size_t)(s->init_count - idx) * sizeof(s->init_sizes[0]));
    }
    if (is_label) {
        /* Full sizeof (not sizeof(...) - 1), matching append_global_init
         * above: strncpy's own length argument exactly matching a source
         * GCC can prove is exactly that long reads as guaranteed
         * truncation to -Wstringop-truncation, even though the explicit
         * NUL write on the next line makes either form equally safe. */
        strncpy(s->init_labels[idx], label, sizeof(s->init_labels[0]));
        s->init_labels[idx][sizeof(s->init_labels[0]) - 1] = 0;
    } else {
        sprintf(s->init_labels[idx], "%ld", v);
    }
    s->init_sizes[idx] = bytes;
    s->init_count++;
    s->init_used += bytes;
}

static void global_init_remove_entries(struct Sym *s, int idx, int count)
{
    int i;

    if (count <= 0) return;
    for (i = idx; i < idx + count && i < s->init_count; ++i)
        s->init_used -= s->init_sizes[i] ? s->init_sizes[i] : 2;
    if (idx + count < s->init_count) {
        memmove(&s->init_labels[idx], &s->init_labels[idx + count],
                (size_t)(s->init_count - idx - count) * sizeof(s->init_labels[0]));
        memmove(&s->init_sizes[idx], &s->init_sizes[idx + count],
                (size_t)(s->init_count - idx - count) * sizeof(s->init_sizes[0]));
    }
    s->init_count -= count;
}

static void global_init_write_label_at(struct Sym *s, int off, const char *label, int bytes)
{
    int idx;
    int start;
    int consumed;
    int count;
    int i;

    if (bytes <= 0) bytes = 2;
    if (off < 0) {
        error_here("negative initializer offset");
        return;
    }

    global_init_pad_to_offset(s, off);
    idx = global_init_entry_at_offset(s, off, &start);
    if (idx == s->init_count) {
        append_global_init(s, label, 0, bytes, 1);
        return;
    }
    if (idx < 0) {
        error_here("initializer designator overlaps address constant");
        return;
    }

    consumed = 0;
    count = 0;
    for (i = idx; i < s->init_count && consumed < bytes; ++i) {
        if (s->init_sizes[i] != 1) {
            error_here("initializer designator overlaps address constant");
            return;
        }
        consumed++;
        count++;
    }
    while (consumed < bytes) {
        append_global_init(s, NULL, 0, 1, 0);
        consumed++;
        count++;
    }
    global_init_remove_entries(s, idx, count);
    global_init_insert_entry_at(s, idx, label, 0, bytes, 1);
}

static void global_init_write_value_at(struct Sym *s, int off, const char *label, long v, int bytes, int is_label)
{
    int i;
    unsigned long uv;

    if (bytes <= 0) bytes = 2;
    if (!is_label && bytes == 1 && type_is_bool(s->type))
        v = v ? 1 : 0;
    if (is_label) {
        global_init_write_label_at(s, off, label, bytes);
        return;
    }

    uv = (unsigned long)v;
    for (i = 0; i < bytes; ++i)
        global_init_write_byte_at(s, off + i, (unsigned int)((uv >> (8 * i)) & 255UL));
}

/*
 * BUG-160 (C99 6.7.8p19/21): when a brace group initializes a whole sub-object
 * that was already partly covered by earlier designators, every entry-list
 * entry overlapping [off, off+size) must become a zero entry: omitted
 * elements of the initialized object reset even when earlier designators
 * set them. Entries outside the span (sibling rows/fields) are untouched, and
 * callers only invoke this when the brace group names the entire sub-object,
 * so single-element designators never widen the span. The run of entries
 * fully inside the span is replaced in place; if the run covers fewer bytes
 * than the span, zero entries are inserted (later entries shift right).
 * Straddling or over-running entry layouts leave the image untouched.
 */
static void global_init_zero_range_at(struct Sym *s, int off, int size)
{
    int i, cur, sz, end, first, last, run_end, zeros, run_entries, shift;

    if (size <= 0 || off < 0) return;
    if (s->init_used <= off) return;   /* fresh span: emitter zero-fills image tail */
    end = off + size;
    first = -1; last = -1; cur = 0;
    for (i = 0; i < s->init_count; ++i) {
        sz = s->init_sizes[i] ? s->init_sizes[i] : 2;
        if (cur >= end) break;
        if (cur + sz > off) {
            if (cur < off) return;   /* straddling entry: unexpected, leave image alone */
            if (first < 0) first = i;
            last = i;
        }
        cur += sz;
    }
    if (first < 0) return;
    run_end = 0;
    for (i = 0; i <= last; ++i)
        run_end += s->init_sizes[i] ? s->init_sizes[i] : 2;
    if (run_end > end) return;   /* run swallows bytes past span end: unexpected */
    zeros = end - off;
    run_entries = last - first + 1;
    shift = zeros - run_entries;   /* >= 0 always (each entry >= 1 byte) */
    if (shift > 0) {
        grow_init_cap(s, s->init_count + shift);
        if (last + 1 < s->init_count) {
            memmove(&s->init_labels[last + 1 + shift], &s->init_labels[last + 1],
                    (size_t)(s->init_count - last - 1) * sizeof(s->init_labels[0]));
            memmove(&s->init_sizes[last + 1 + shift], &s->init_sizes[last + 1],
                    (size_t)(s->init_count - last - 1) * sizeof(s->init_sizes[0]));
        }
        s->init_count += shift;
    }
    for (i = first; i < first + zeros; ++i) {
        sprintf(s->init_labels[i], "0");
        s->init_sizes[i] = 1;
    }
    s->init_used += end - run_end;
}

static void global_init_write_char_array_string_at(struct Sym *s, int baseoff, int count, const char *str, int n)
{
    int i;

    if (count <= 0)
        return;

    if (n > count) {
        error_here("string initializer too long for char array field");
        n = count;
    }

    for (i = 0; i < n; ++i)
        global_init_write_value_at(s, baseoff + i, NULL, (unsigned char)str[i], 1, 0);
    while (i < count) {
        global_init_write_value_at(s, baseoff + i, NULL, 0, 1, 0);
        i++;
    }
}

static void parse_global_init_array_at(struct Sym *s, int elem_type, int count, int elem_size, int baseoff)
{
    int n;
    int maxn;
    int had_brace;
    int parse_elem_size;

    if (elem_size <= 0) elem_size = type_size(elem_type);
    if (elem_size <= 0) elem_size = 2;
    parse_elem_size = elem_size;
    if (count <= 0 && s->is_array && s->dim_count > 1 && s->dims[0] == 0) {
        parse_elem_size = type_size(elem_type);
        if (parse_elem_size <= 0) parse_elem_size = 2;
    }

    if ((elem_type & 15) == TYPE_CHAR && type_ptr_depth(elem_type) == 0 &&
        g_lex.tok.kind == TOK_STR) {
        char *lit;
        int is_wide;
        int litlen;
        lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
        if (is_wide)
            error_here("wide string cannot initialize char array field");
        else
            global_init_write_char_array_string_at(s, baseoff, count, lit, litlen);
        free(lit);
        return;
    }

    had_brace = 0;
    if (g_lex.tok.kind == '{') {
        next_token();
        had_brace = 1;
    }
    n = 0;
    maxn = 0;
    while (g_lex.tok.kind != TOK_EOF && (had_brace || count <= 0 || n < count) &&
           (had_brace || g_lex.tok.kind != '}')) {
        if (had_brace && g_lex.tok.kind == '}')
            break;
        if (had_brace && g_lex.tok.kind == '[') {
            next_token();
            n = parse_typed_designator_index_expr();
            expect(']');
            if (g_lex.tok.kind != '.' || !type_is_struct_object(elem_type))
                expect('=');
        }
        if (n < 0 || (count > 0 && n >= count)) {
            error_here("too many initializer elements");
            skip_initializer_or_decl_tail();
            break;
        }
        parse_global_init_type_at(s, elem_type, parse_elem_size, baseoff + n * parse_elem_size);
        n++;
        if (n > maxn) maxn = n;
        if (!had_brace && count > 0 && n >= count)
            break;
        if (!accept(',')) break;
        if (had_brace && g_lex.tok.kind == '}') break;
    }
    if (had_brace)
        expect('}');
    /*
     * Omitted first dimension on an array of structs, e.g.
     *     static const Instr prog[] = { {..}, {..}, {..} };
     *     static const Instr grid[][2] = { {..}, {..}, {..}, {..} };
     * parse_global_init_struct/_type consumes one whole struct per top-level
     * element, so `n` is the number of fully parsed struct objects.  The
     * struct-array branch in parse_global_init_list returns immediately
     * without inferring the size, so record the first dimension here.  For
     * multidimensional arrays, elem_size is the first-dimension stride.
     */
    if (count <= 0 && s->is_array && s->array_len == 0 && s->dim_count > 0 && s->dims[0] == 0) {
        int inner;
        int rows;
        int stride;

        inner = sym_array_inner_count_from(s, 1);
        if (inner <= 0)
            inner = 1;
        rows = (maxn + inner - 1) / inner;
        stride = elem_size;
        if (stride <= 0) {
            int base = type_size(elem_type);
            if (base <= 0) base = 2;
            stride = inner * base;
        }

        s->dims[0] = rows;
        s->array_len = rows;
        s->size = rows * stride;
        if (s->elem_size <= 0)
            s->elem_size = stride;
    }
}

void parse_global_init_array(struct Sym *s, int elem_type, int count, int elem_size)
{
    parse_global_init_array_at(s, elem_type, count, elem_size, global_init_used_bytes(s));
}

/* Fills the subarray of A that starts at dimension LEVEL and at innermost
 * struct *NP of the object at BASEOFF (the file-scope counterpart of
 * parse_auto_init_array_level).  *NP is left after the subarray, or after the
 * last struct named while the outermost extent is open. */
static void parse_global_init_grid_level(struct Sym *s, const struct InitArray *a,
                                         int baseoff, int *np, int level)
{
    int start = np[0];
    int open = level == 0 && a->dims[0] <= 0;
    int limit = open ? 0x7fffffff : start + init_array_elems_from_level(a, level);
    int maxn = np[0];
    int had_brace = accept('{');
    /* BUG-160 (C99 6.7.8p19/21): a brace group that names this whole
     * sub-array resets elements earlier designators may have set inside it;
     * sibling sub-arrays at other offsets are not touched.  An open (unsized)
     * outer dimension has no finite span to reset; inner levels still do. */
    if (had_brace && !open)
        global_init_zero_range_at(s, baseoff + start * a->leaf_size,
                                  (limit - start) * a->leaf_size);

    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}') {
        int child_level = level + 1;
        int chained = 0;
        int designated = 0;

        if (g_lex.tok.kind == '[') {
            child_level = level;
            np[0] = start + init_array_designators(a, &child_level);
            designated = 1;
            chained = child_level >= a->dim_count && g_lex.tok.kind == '.';
            if (!chained)
                expect('=');
        }
        if (np[0] >= limit) {
            error_here("too many initializer elements");
            skip_initializer_or_decl_tail();
            break;
        }
        /* After brace-elided items a brace opens the next element of the
         * innermost subarray still open, not a new subarray of this level. */
        if (!designated && g_lex.tok.kind == '{')
            child_level = init_array_brace_level(a, level, np[0]);
        if (g_lex.tok.kind == '{' && child_level < a->dim_count && !chained) {
            parse_global_init_grid_level(s, a, baseoff, np, child_level);
        } else {
            parse_global_init_type_at(s, a->elem_type, a->leaf_size,
                                      baseoff + np[0] * a->leaf_size);
            np[0]++;
        }
        if (np[0] > maxn)
            maxn = np[0];
        if (!had_brace && np[0] >= limit)
            break;
        if (!accept(','))
            break;
        if (g_lex.tok.kind == '}')
            break;
    }
    if (had_brace)
        expect('}');
    np[0] = open || maxn > limit ? maxn : limit;
}

/* An array of structs with more than one dimension, e.g.
 * `struct P w[2][2] = { { {1,2}, {3,4} }, ... }` or `grid[][2] = {...}`.  The
 * lexer is on the opening brace. */
static void parse_global_init_grid(struct Sym *s)
{
    struct InitArray a;
    int n = 0;

    init_array_from_sym(&a, s);
    parse_global_init_grid_level(s, &a, global_init_used_bytes(s), &n, 0);
    if (s->array_len == 0 && s->dims[0] == 0) {
        int inner = init_array_elems_from_level(&a, 1);
        int rows;
        int stride;

        if (inner <= 0)
            inner = 1;
        rows = (n + inner - 1) / inner;
        stride = inner * a.leaf_size;
        s->dims[0] = rows;
        s->array_len = rows;
        s->size = rows * stride;
        if (s->elem_size <= 0)
            s->elem_size = stride;
    }
}

static int field_array_stride(struct FieldDef *fd, int level)
{
    int i;
    int stride;

    stride = fd->elem_size;
    if (stride <= 0) stride = type_size(fd->elem_type);
    if (stride <= 0) stride = 2;
    for (i = level + 1; i < fd->dim_count; ++i)
        stride *= fd->dims[i];
    return stride;
}

/* FieldDef keeps every array bound, while parse_global_init_array_at() is a
 * one-dimensional primitive.  Preserve the brace nesting and compute each
 * row's stride here so arrays such as char a[2][2] and struct S a[2][3]
 * initialize their scalar/aggregate leaves at the correct offsets. */
static void parse_global_init_field_array_from(struct Sym *s, struct FieldDef *fd, int level,
                                               int baseoff, int start);

static void parse_global_init_field_array_at(struct Sym *s, struct FieldDef *fd, int level, int baseoff)
{
    parse_global_init_field_array_from(s, fd, level, baseoff, 0);
}

/* START is the first element a braceless walk fills: a designator such as
 * `[1][0] = 3, 4` continues with the rest of row 1. */
static void parse_global_init_field_array_from(struct Sym *s, struct FieldDef *fd, int level,
                                               int baseoff, int start)
{
    int count;
    int n;
    int had_brace;

    count = fd->dims[level];

    if (level + 1 == fd->dim_count && start == 0 &&
        (fd->elem_type & 15) == TYPE_CHAR && type_ptr_depth(fd->elem_type) == 0) {
        char *lit;
        int is_wide;
        int litlen;
        lit = read_char_array_string_initializer(1, &is_wide, &litlen);
        if (lit != NULL) {
            if (is_wide)
                error_here("wide string cannot initialize char array field");
            else
                global_init_write_char_array_string_at(s, baseoff, count, lit, litlen);
            free(lit);
            return;
        }
    }

    had_brace = start == 0 && accept('{');
    /* BUG-160: a braced row/sub-array field initializer resets elements
     * earlier designators may have set inside the row.  start != 0 means a
     * designator continues a braceless walk, which names only part of a row
     * and must not reset it. */
    if (had_brace)
        global_init_zero_range_at(s, baseoff, count * field_array_stride(fd, level));
    n = start;
    while (g_lex.tok.kind != TOK_EOF &&
           (!had_brace || g_lex.tok.kind != '}')) {
        int sub_level = level;
        int sub_base = baseoff;
        int outer = n;
        int chained = 0;

        if (had_brace && g_lex.tok.kind == '[') {
            next_token();
            n = parse_typed_designator_index_expr();
            expect(']');
            outer = n;
            if (n < 0 || n >= count) {
                error_here("array initializer designator out of range");
                skip_initializer_or_decl_tail();
                break;
            }
            /* Further subscripts of the same chain walk down the member. */
            while (g_lex.tok.kind == '[' && sub_level + 1 < fd->dim_count) {
                int idx;

                next_token();
                idx = parse_typed_designator_index_expr();
                expect(']');
                if (idx < 0 || idx >= fd->dims[sub_level + 1]) {
                    error_here("array initializer designator out of range");
                    skip_initializer_or_decl_tail();
                    return;
                }
                sub_base += n * field_array_stride(fd, sub_level);
                ++sub_level;
                n = idx;
            }
            chained = sub_level > level;
            if (g_lex.tok.kind != '.' || sub_level + 1 != fd->dim_count ||
                !type_is_struct_object(fd->elem_type))
                expect('=');
        }
        if (n < 0 || n >= fd->dims[sub_level]) {
            error_here("array initializer designator out of range");
            skip_initializer_or_decl_tail();
            break;
        }
        if (sub_level + 1 < fd->dim_count)
            parse_global_init_field_array_at(s, fd, sub_level + 1,
                                             sub_base + n * field_array_stride(fd, sub_level));
        else if (chained && g_lex.tok.kind != '{' && g_lex.tok.kind != '.' &&
                 !type_is_struct_object(fd->elem_type))
            parse_global_init_field_array_from(s, fd, sub_level, sub_base, n);
        else
            parse_global_init_type_at(s, fd->elem_type, fd->elem_size,
                                      sub_base + n * field_array_stride(fd, sub_level));
        n = outer + 1;
        /* A braceless walk ends with its subobject; leave the comma to the
         * enclosing initializer unless more elements of this one follow. */
        if (!had_brace && n >= count)
            break;
        if (!had_brace) {
            LexState ls = lex_save();

            if (accept(',') && (g_lex.tok.kind == '[' || g_lex.tok.kind == '.' ||
                                g_lex.tok.kind == '}')) {
                lex_restore(&ls);
                break;
            }
            lex_restore(&ls);
        }
        if (!accept(',')) break;
        if (had_brace && g_lex.tok.kind == '}') break;
    }
    if (had_brace) {
        if (n >= count && g_lex.tok.kind != '}') {
            error_here("too many initializer elements");
            skip_initializer_or_decl_tail();
        }
        expect('}');
    }
}

static int field_def_index(struct FieldDef *fd)
{
    if (fd == NULL)
        return -1;
    return (int)(fd - field_defs);
}

static void parse_global_designated_field(struct Sym *s, struct FieldDef *fd,
                                          int baseoff)
{
    int level = 0;

    baseoff += fd->offset;
    while (g_lex.tok.kind == '.' || g_lex.tok.kind == '[') {
        if (accept('[')) {
            int idx = parse_typed_designator_index_expr();
            expect(']');
            if (!fd->is_array || level >= fd->dim_count ||
                idx < 0 || idx >= fd->dims[level]) {
                error_here("array initializer designator out of range");
                skip_initializer_or_decl_tail();
                return;
            }
            baseoff += idx * field_array_stride(fd, level++);
        } else {
            int type = fd->is_array ? fd->elem_type : fd->type;

            if (fd->is_array && level < fd->dim_count) {
                error_here("field initializer designator is not a struct");
                skip_initializer_or_decl_tail();
                return;
            }
            next_token();
            fd = g_lex.tok.kind == TOK_ID
                ? find_field_def(type_struct_id(type), g_lex.tok.text) : NULL;
            if (fd == NULL) {
                error_here("unknown field initializer designator");
                skip_initializer_or_decl_tail();
                return;
            }
            baseoff += fd->offset;
            level = 0;
            next_token();
        }
    }
    expect('=');
    if (fd->is_array && level < fd->dim_count)
        parse_global_init_field_array_at(s, fd, level, baseoff);
    else if (fd->bit_width > 0) {
        unsigned int unit = 0;
        int i;
        for (i = 0; i < 2; ++i) {
            int index = global_init_entry_at_offset(s, baseoff + i, NULL);
            if (index >= 0 && index < s->init_count && s->init_sizes[index] == 1)
                unit |= (unsigned int)strtoul(s->init_labels[index], NULL, 10) << (8 * i);
        }
        unit &= ~bitfield_field_mask(fd);
        unit |= bitfield_init_part(fd, parse_struct_init_const_value());
        global_init_write_value_at(s, baseoff, NULL, (long)unit, 2, 0);
    } else
        parse_global_init_type_at(s, fd->is_array ? fd->elem_type : fd->type,
                                  fd->is_array ? fd->elem_size : fd->size, baseoff);
}

static void parse_global_init_struct_at(struct Sym *s, int type, int baseoff)
{
    int sid;
    int i;
    int is_union;
    int had_brace;
    int array_member_designator;
    /* Bit-field storage units already written at this struct level; a revisit
     * via out-of-order designators must merge with the earlier value because
     * each unit write covers the whole 16-bit word. */
    int bf_unit_offs[32];
    unsigned int bf_unit_vals[32];
    int bf_nunits;

    bf_nunits = 0;

    sid = type_struct_id(type);
    is_union = (sid > 0 && sid <= nstruct_defs && struct_defs[sid - 1].is_union);

    had_brace = 0;
    if (g_lex.tok.kind == '{') {
        next_token();
        had_brace = 1;
    }
    array_member_designator = !had_brace && g_lex.tok.kind == '.';

    /* BUG-160: a braced struct initializer resets every field of that struct
     * that earlier designators may have set; the struct's own storage is the
     * span.  Unions share storage across members and keep their own path. */
    if (had_brace && !is_union && sid > 0 && sid <= nstruct_defs &&
        struct_defs[sid - 1].size > 0)
        global_init_zero_range_at(s, baseoff, struct_defs[sid - 1].size);

    if (is_union) {
        struct FieldDef *first;
        first = NULL;
        for (i = 0; i < nfield_defs; ++i) {
            if (field_defs[i].parent_struct_id == sid && !field_defs[i].is_promoted) {
                first = &field_defs[i];
                break;
            }
        }

        if (first && g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}') {
            if (accept('.')) {
                struct FieldDef *fd = g_lex.tok.kind == TOK_ID
                    ? find_field_def(sid, g_lex.tok.text) : NULL;
                if (fd == NULL) {
                    error_here("unknown field initializer designator");
                    skip_initializer_or_decl_tail();
                } else {
                    next_token();
                    parse_global_designated_field(s, fd, baseoff);
                }
            } else if (first->is_array)
                parse_global_init_field_array_at(s, first, 0, baseoff);
            else
                parse_global_init_type_at(s, first->type, first->size, baseoff);

            /* Braceless union element in an array (static U a[] = {1,2,3})
             * stops after its single initializer; the array loop owns the
             * comma.  Only a braced element may report extra members. */
            if (had_brace && accept(',')) {
                if (g_lex.tok.kind != '}') {
                    error_here("too many union initializer elements");
                    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}')
                        next_token();
                }
            }
        }

        if (had_brace)
            expect('}');
        return;
    }

    for (i = 0; i < nfield_defs && g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}'; ++i) {
        struct FieldDef *fd;
        int initialized = 0;
        if (g_lex.tok.kind == '.') {
            next_token();
            if (g_lex.tok.kind != TOK_ID) {
                error_here("expected a field designator, such as '.field = value'");
                while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}')
                    next_token();
                break;
            }
            fd = find_field_def(sid, g_lex.tok.text);
            if (fd == NULL) {
                error_here("unknown field initializer designator");
                while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}')
                    next_token();
                break;
            }
            i = field_def_index(fd);
            next_token();
            if (g_lex.tok.kind == '.' || g_lex.tok.kind == '[') {
                parse_global_designated_field(s, fd, baseoff);
                initialized = 1;
            } else
                expect('=');
        } else {
            fd = &field_defs[i];
            if (fd->parent_struct_id != sid || fd->is_promoted)
                continue;
        }

        if (!initialized && fd->bit_width > 0) {
            int unit_off;
            int k;
            int stop;
            unsigned int unit;

            unit = pack_struct_bitfield_unit(sid, i, fd, 1, had_brace,
                bf_unit_offs, bf_unit_vals, &bf_nunits,
                (int)(sizeof(bf_unit_offs) / sizeof(bf_unit_offs[0])),
                &unit_off, &k, &stop);
            global_init_write_value_at(s, baseoff + unit_off, NULL, (long)(unit & 0xffffU), 2, 0);
            if (k > i)
                i = k - 1;
            if (stop)
                break;
            /* Restart the field scan when a designator stopped the packing
             * loop, so it is handled even when this unit's owner was the last
             * declared field. */
            if (g_lex.tok.kind == '.')
                i = -1;
            continue;
        }

        if (!initialized && fd->is_array)
            parse_global_init_field_array_at(s, fd, 0, baseoff + fd->offset);
        else if (!initialized)
            parse_global_init_type_at(s, fd->type, fd->size, baseoff + fd->offset);

        if (!had_brace && next_parent_field_index(sid, i + 1) < 0)
            break;
        if (array_member_designator && g_lex.tok.kind == ',') {
            LexState comma = lex_save();
            next_token();
            /* Another array designator belongs to the enclosing list.
             * An ordinary initializer continues with the next field. */
            if (g_lex.tok.kind == '[' || g_lex.tok.kind == '}') {
                lex_restore(&comma);
                break;
            }
        } else if (!accept(',')) {
            break;
        }
        if (g_lex.tok.kind == '}') break;
        if (g_lex.tok.kind == '.') i = -1;
    }
    if (had_brace)
        expect('}');
}

void parse_global_init_struct(struct Sym *s, int type)
{
    parse_global_init_struct_at(s, type, global_init_used_bytes(s));
}

static void parse_global_init_type_at(struct Sym *s, int type, int size, int baseoff)
{
    long v;
    char label[64];
    int k;

    if ((type & TYPE_STRUCT) && type_ptr_depth(type) == 0) {
        parse_global_init_struct_at(s, type, baseoff);
        return;
    }

    if (accept('{')) {
        parse_global_init_type_at(s, type, size, baseoff);
        accept(',');
        expect('}');
        return;
    }

    if ((type & 15) == TYPE_FLOAT && type_ptr_depth(type) == 0) {
        unsigned long bits;
        if (parse_float_static_init(&bits))
            global_init_write_value_at(s, baseoff, NULL, (long)bits, 4, 0);
        else {
            error_here("float initializer must be constant");
            if (g_lex.tok.kind != ',' && g_lex.tok.kind != '}') next_token();
        }
        return;
    }

    k = parse_global_init_atom(&v, label, sizeof(label));
    if (k == 1)
    {
        if (type_is_bool(type))
            v = v ? 1 : 0;
        global_init_write_value_at(s, baseoff, NULL, v, size, 0);
    }
    else if (k == 2)
        global_init_write_value_at(s, baseoff, label, 0, size, 1);
    else
        next_token();
}

/* Consumes one excess initializer element without storing it, so the parser
 * can report each surplus element separately (as the automatic-array path
 * does) instead of writing it past the object.  Brackets balance: a group
 * element (`{...}`, `[i] = ...`, `(cast) ...`) is consumed whole.  A depth-0
 * ',' or ';' ends the element (the separator is left for the caller), and a
 * depth-0 '}' is left unconsumed for the enclosing group's expect('}'). */
static void skip_excess_initializer_element(void)
{
    int depth;

    depth = 0;

    while (g_lex.tok.kind != TOK_EOF) {
        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{') {
            depth++;
            next_token();
            continue;
        }
        if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}') {
            if (depth == 0)
                return;
            depth--;
            next_token();
            continue;
        }
        if (depth == 0 && (g_lex.tok.kind == ',' || g_lex.tok.kind == ';'))
            return;
        next_token();
    }
}

void parse_global_scalar_array_init_scalar(struct Sym *s, int *np)
{
    long v;
    int k;
    int n;
    int elem_bytes;

    /* Optional braces may wrap a scalar array element, including a string
     * literal used to initialize a pointer element.  Real array-dimension
     * braces are handled by parse_global_scalar_array_init_level before it
     * delegates here. */
    if (accept('{')) {
        parse_global_scalar_array_init_scalar(s, np);
        accept(',');
        expect('}');
        return;
    }

    n = np[0];
    grow_init_cap(s, n + 1);

    s->init_labels[n][0] = 0;

    elem_bytes = type_size(s->type);
    if (elem_bytes <= 0)
        elem_bytes = 2;

    if ((s->type & 15) == TYPE_FLOAT && type_ptr_depth(s->type) == 0) {
        unsigned long bits;
        if (parse_float_static_init(&bits)) {
            sprintf(s->init_labels[n], "%lu", bits);
            s->init_sizes[n] = 4;
            np[0] = n + 1;
        } else {
            error_here("float initializer must be constant");
            if (g_lex.tok.kind != ',' && g_lex.tok.kind != '}')
                next_token();
        }
    } else {
        k = parse_global_init_atom(&v, s->init_labels[n],
                                   sizeof(s->init_labels[n]));
        if (k == 1) {
            if (type_is_bool(s->type))
                v = v ? 1 : 0;
            sprintf(s->init_labels[n], "%ld", v);
            s->init_sizes[n] = elem_bytes;
            np[0] = n + 1;
        } else if (k == 2) {
            s->init_sizes[n] = elem_bytes;
            np[0] = n + 1;
        } else {
            if (g_lex.tok.kind != ',' && g_lex.tok.kind != '}')
                next_token();
        }
    }
}

void parse_global_scalar_array_zero_to(struct Sym *s, int *np, int limit)
{
    int elem_bytes;

    elem_bytes = type_size(s->type);
    if (elem_bytes <= 0)
        elem_bytes = 2;

    while (np[0] < limit) {
        grow_init_cap(s, np[0] + 1);
        sprintf(s->init_labels[np[0]], "0");
        s->init_sizes[np[0]] = elem_bytes;
        np[0] = np[0] + 1;
    }
}

void parse_global_scalar_array_init_level(struct Sym *s, int *np, int level)
{
    int start;
    int limit;
    int had_brace;
    int high_water;
    struct InitArray arr;

    start = np[0];
    high_water = start;
    init_array_from_sym(&arr, s);
    limit = start + sym_array_elems_from_level(s, level);
    had_brace = accept('{');

    /* A string literal initializes one complete row of a multidimensional
     * character array.  It is not a pointer-valued scalar atom: copy its
     * bytes (and terminating NUL when it fits) inline, then zero-fill the
     * rest of this row.  C's brace elision permits both { { "a" }, { "b" } }
     * and { "a", "b" }, so the row need not have its own opening brace. */
    if ((s->type & 15) == TYPE_CHAR && type_ptr_depth(s->type) == 0 &&
        g_lex.tok.kind == TOK_STR && level + 1 >= s->dim_count) {
        char *lit;
        int is_wide;
        int litlen;
        int i;

        lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
        if (is_wide) {
            error_here("wide string cannot initialize char array row");
        } else {
            if (litlen > limit - start)
                error_here("string initializer too long for char array row");
            for (i = 0; i < litlen && np[0] < limit; ++i) {
                grow_init_cap(s, np[0] + 1);
                sprintf(s->init_labels[np[0]], "%u",
                        (unsigned char)lit[i]);
                s->init_sizes[np[0]] = 1;
                np[0] = np[0] + 1;
            }
            if (np[0] < limit) {
                grow_init_cap(s, np[0] + 1);
                sprintf(s->init_labels[np[0]], "0");
                s->init_sizes[np[0]] = 1;
                np[0] = np[0] + 1;
            }
            parse_global_scalar_array_zero_to(s, np, limit);
        }
        free(lit);
        if (had_brace) {
            accept(',');
            expect('}');
        }
        return;
    }

    if (!had_brace) {
        parse_global_scalar_array_init_scalar(s, np);
        return;
    }

    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}') {
        int child_level = level + 1;
        if (g_lex.tok.kind == '[') {
            int target;

            child_level = level;
            target = start + init_array_designators(&arr, &child_level);
            expect('=');
            if (target > high_water)
                parse_global_scalar_array_zero_to(s, &high_water, target);
            *np = target;
        } else if (g_lex.tok.kind == '{') {
            /* After brace-elided items a brace opens the next element of the
             * innermost subarray still open. */
            child_level = init_array_brace_level(&arr, level, *np);
        }
        child_level = init_array_string_level(&arr, child_level, *np);
        /* A sized subarray is full: one more element inside these braces is
         * excess (C99 6.7.8p19/20 bounds every brace group by its extent).
         * Report each surplus element as the automatic-array initializer
         * does instead of writing past the object.  Omitted/zero extents
         * (limit == start) have no bound to enforce here. */
        if (limit > start && *np >= limit) {
            error_here("too many initializer elements");
            skip_excess_initializer_element();
            if (!accept(','))
                break;
            if (g_lex.tok.kind == '}')
                break;
            continue;
        }
        if ((g_lex.tok.kind == '{' ||
             (g_lex.tok.kind == TOK_STR && (s->type & 15) == TYPE_CHAR &&
              type_ptr_depth(s->type) == 0)) &&
            child_level < s->dim_count)
            parse_global_scalar_array_init_level(s, np, child_level);
        else
            parse_global_scalar_array_init_scalar(s, np);
        if (*np > high_water)
            high_water = *np;

        if (!accept(','))
            break;
        if (g_lex.tok.kind == '}')
            break;
    }
    expect('}');

    *np = high_water;
    parse_global_scalar_array_zero_to(s, np, limit);
}



void parse_global_init_list(struct Sym *s)
{
    int n;
    int maxn;
    int elems;
    long v;
    int k;
    char *lit;
    int is_wide;
    int litlen;
    struct InitArray arr;

    if (!accept('='))
        return;

    /*
     * C permits char arrays to be initialized by one or more adjacent
     * string literals:
     *     static char s[6] = "he" "llo";
     * The lexer already decodes escapes into tok.text.  Store the bytes in
     * init_labels[] as decimal strings so the existing data emitter can use
     * the normal 1-byte array path.  Add the trailing NUL if there is room in
     * the declared object.
     */
    if (s->is_array && (s->type & 15) == TYPE_CHAR && type_ptr_depth(s->type) == 0 &&
        (lit = read_char_array_string_initializer(s->dim_count <= 1, &is_wide, &litlen)) != NULL) {
        n = 0;
        if (is_wide)
            error_here("wide string cannot initialize char array");
        else if (s->dim_count <= 1 && s->size > 0 && litlen > s->size) {
            error_here("string initializer too long for char array");
            litlen = s->size;
        }
        for (; n < litlen; ++n) {
            grow_init_cap(s, n + 1);
            sprintf(s->init_labels[n], "%u", (unsigned char)lit[n]);
            s->init_sizes[n] = 1;
        }
        free(lit);

        /* For C89 forms like:
         *     static char s[] = "hello";
         * infer the array size from the string literal plus the terminating
         * NUL.  Callers mark omitted-dimension arrays with is_array set and
         * size/array_len left as zero.
         */
        if (s->size == 0 || s->array_len == 0) {
            grow_init_cap(s, n + 1);
            sprintf(s->init_labels[n], "0");
            s->init_sizes[n] = 1;
            n++;
            s->size = n;
            s->array_len = n;
            s->elem_size = 1;
            if (s->dim_count == 1)
                s->dims[0] = n;
        } else if (n < s->size) {
            grow_init_cap(s, n + 1);
            sprintf(s->init_labels[n], "0");
            s->init_sizes[n] = 1;
            n++;
        }

        while (s->size > 0 && n < s->size) {
            grow_init_cap(s, n + 1);
            sprintf(s->init_labels[n], "0");
            s->init_sizes[n] = 1;
            n++;
        }

        s->has_init = 1;
        s->init_count = n;
        s->init_used = n;   /* every string entry is one byte */
        return;
    }

    /*
     * Aggregate initializers for structs and arrays of structs/unions are
     * flattened field-by-field so each emitted element uses the correct byte
     * width.  Handle them BEFORE consuming the array's opening brace so that
     * parse_global_init_array / parse_global_init_struct own every brace
     * symmetrically (each element, including the first, consumes its own
     * brace).  Consuming the array brace here first used to leave the first
     * element's brace to be eaten by parse_global_init_array -- an off-by-one
     * that balanced for plain structs but broke union array elements.
     */
    if ((s->type & TYPE_STRUCT) && type_ptr_depth(s->type) == 0 && g_lex.tok.kind == '{') {
        s->init_count = 0;
        s->init_used = 0;
        if (s->is_array && s->dim_count > 1)
            parse_global_init_grid(s);
        else if (s->is_array)
            parse_global_init_array(s, s->type, s->array_len, s->elem_size);
        else
            parse_global_init_struct(s, s->type);
        s->has_init = 1;
        return;
    }

    if (!accept('{')) {
        if (!s->is_array) {
            if ((s->type & TYPE_STRUCT) && type_ptr_depth(s->type) == 0) {
                error_here("struct initializer list expected");
                skip_initializer_or_decl_tail();
                return;
            }
            s->has_init = 1;
            grow_init_cap(s, 1);
            if ((s->type & 15) == TYPE_FLOAT && type_ptr_depth(s->type) == 0) {
                unsigned long bits;
                if (parse_float_static_init(&bits)) {
                    sprintf(s->init_labels[0], "%lu", bits);
                    s->init_sizes[0] = 4;
                    s->init_count = 1;
                    s->init_used = 4;
                }
            } else {
                k = parse_global_init_atom(&v, s->init_labels[0],
                                           sizeof(s->init_labels[0]));
                if (k == 1) {
                    if (type_is_bool(s->type))
                        v = v ? 1 : 0;
                    s->init_value = v;
                    s->init_count = 0;
                    s->init_used = 0;
                } else if (k == 2) {
                    s->init_sizes[0] = type_size(s->type);
                    if (s->init_sizes[0] <= 0) s->init_sizes[0] = 2;
                    s->init_count = 1;
                    s->init_used = s->init_sizes[0];
                }
            }
        } else {
            error_here("array initializer list expected");
            while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != ';' && g_lex.tok.kind != ',')
                next_token();
        }
        return;
    }

    n = 0;
    maxn = 0;
    /* Element bound for a sized array: once every element is initialized, a
     * further one is excess and must be reported, not stored past the object
     * (C99 6.7.8p19/20).  Omitted-extent arrays (array_len == 0) infer their
     * size from the initializer below, so they stay unbounded here. */
    elems = (s->is_array && s->array_len > 0) ? sym_array_total_elems(s) : 0;
    init_array_from_sym(&arr, s);
    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}') {
        int child_level = 1;
        if (g_lex.tok.kind == '[') {
            int target;

            child_level = 0;
            target = init_array_designators(&arr, &child_level);
            expect('=');
            if (target > maxn)
                parse_global_scalar_array_zero_to(s, &maxn, target);
            n = target;
        } else if (g_lex.tok.kind == '{') {
            child_level = init_array_brace_level(&arr, 0, n);
        }
        child_level = init_array_string_level(&arr, child_level, n);
        if (elems > 0 && n >= elems) {
            error_here("too many initializer elements");
            skip_excess_initializer_element();
            if (!accept(','))
                break;
            if (g_lex.tok.kind == '}')
                break;
            continue;
        }
        if ((g_lex.tok.kind == '{' ||
             (g_lex.tok.kind == TOK_STR && (s->type & 15) == TYPE_CHAR &&
              type_ptr_depth(s->type) == 0)) && child_level < s->dim_count)
            parse_global_scalar_array_init_level(s, &n, child_level);
        else
            parse_global_scalar_array_init_scalar(s, &n);
        if (n > maxn) maxn = n;
        if (!accept(','))
            break;
        if (g_lex.tok.kind == '}')
            break;
    }

    expect('}');
    if (maxn > n)
        n = maxn;
    if (s->is_array && s->array_len > 0) {
        int total;
        total = sym_array_total_elems(s);
        parse_global_scalar_array_zero_to(s, &n, total);
    }
    s->has_init = 1;
    s->init_count = n;
    s->init_used = global_init_used_bytes(s);
    if (s->is_array && (s->array_len == 0 || s->size == 0)) {
        int elem_bytes;
        elem_bytes = type_size(s->type);
        if (elem_bytes <= 0) elem_bytes = 2;

        infer_omitted_first_dim_from_init(s, n);

        if (s->array_len == 0) {
            s->array_len = n;
            if (s->dim_count == 1)
                s->dims[0] = n;
        }

        /* The inferred first dimension rounds the initializer count up to a
         * whole number of rows, so the final row can be only partially
         * designated (C11 6.7.9p22).  Zero-fill the remaining innermost
         * elements, as the sized-array path above does, before deriving the
         * object size; otherwise the last row reads the next object. */
        if (s->dim_count > 1 && s->array_len > 0) {
            int total = sym_array_total_elems(s);
            if (total > n) {
                parse_global_scalar_array_zero_to(s, &n, total);
                s->init_count = n;
                s->init_used = global_init_used_bytes(s);
            }
        }

        if (s->size == 0)
            s->size = n * elem_bytes;
        if (s->elem_size <= 0)
            s->elem_size = elem_bytes;
    }
}
