/**
 * @file dcc_ast.c
 * @brief Owns function-local AST storage and node construction.
 *
 * @par Role
 * Implements arena block allocation and reset, arena-owned string/memory
 * copies, AstNode constructors, child-list growth, the array-row geometry
 * setters the builder calls as each node is built, and small tree/name
 * queries. It contains no parser, MIR lowering, metadata walk, or target-code
 * selection.
 *
 * @par Key entry points
 * ast_arena_init(), ast_arena_alloc(), ast_arena_reset(), ast_new(), and the
 * ast_*() node constructors declared in dcc_ast.h.
 */
#include "dcc.h"
#include "dcc_ast.h"

/* A block large enough that a typical function body needs only one or two.
 * Nodes are ~80 bytes, so 64 KiB holds roughly 800 nodes per block. */
#define AST_BLOCK_SIZE (64u * 1024u)

/* ------------------------------------------------------------------------- *
 * Arena.
 * ------------------------------------------------------------------------- */
void ast_arena_init(struct AstArena *ar)
{
    ar->blocks = NULL;
    ar->nblocks = 0;
    ar->cap_blocks = 0;
    ar->block_size = AST_BLOCK_SIZE;
    ar->used = AST_BLOCK_SIZE;   /* force a fresh block on first alloc */
}

static void ast_arena_add_block(struct AstArena *ar)
{
    if (ar->nblocks >= ar->cap_blocks) {
        int newcap;
        char **nb;
        newcap = (ar->cap_blocks == 0) ? 8 : ar->cap_blocks * 2;
        nb = (char **)xmalloc((size_t)newcap * sizeof(char *));
        if (ar->blocks) {
            int i;
            for (i = 0; i < ar->nblocks; i++)
                nb[i] = ar->blocks[i];
            free(ar->blocks);
        }
        ar->blocks = nb;
        ar->cap_blocks = newcap;
    }
    ar->blocks[ar->nblocks] = (char *)xmalloc(ar->block_size);
    ar->nblocks++;
    ar->used = 0;
}

void *ast_arena_alloc(struct AstArena *ar, size_t n)
{
    char *p;

    /* Round up to pointer alignment so nodes and pointer arrays are aligned. */
    n = (n + (sizeof(void *) - 1)) & ~(size_t)(sizeof(void *) - 1);

    /* A request larger than a block gets its own oversized block. */
    if (n > ar->block_size) {
        char *big = (char *)xmalloc(n);
        /* Park the oversized block at the front of the list but keep the
         * current bump block as the allocation target. */
        if (ar->nblocks >= ar->cap_blocks)
            ast_arena_add_block(ar);   /* ensures capacity, sets a bump block */
        /* Insert big without disturbing the active bump cursor. */
        if (ar->nblocks >= ar->cap_blocks) {
            /* cannot happen after add_block, but stay defensive */
            fatal("ast arena: capacity");
        }
        ar->blocks[ar->nblocks] = big;
        ar->nblocks++;
        return big;
    }

    if (ar->used + n > ar->block_size)
        ast_arena_add_block(ar);

    p = ar->blocks[ar->nblocks - 1] + ar->used;
    ar->used += n;
    return p;
}

void ast_arena_reset(struct AstArena *ar)
{
    /* Keep the first block (amortises re-allocation across functions) and
     * release the rest. */
    int i;
    for (i = 1; i < ar->nblocks; i++)
        free(ar->blocks[i]);
    if (ar->nblocks > 0) {
        ar->nblocks = 1;
        ar->used = 0;
    } else {
        ar->used = ar->block_size;
    }
}

void ast_arena_free(struct AstArena *ar)
{
    int i;

    for (i = 0; i < ar->nblocks; i++)
        free(ar->blocks[i]);
    free(ar->blocks);
    ast_arena_init(ar);
}

/* ------------------------------------------------------------------------- *
 * Node constructors.
 * ------------------------------------------------------------------------- */
struct AstNode *ast_new(struct AstArena *ar, int kind)
{
    struct AstNode *n;
    const char *file;
    size_t file_len;
    n = (struct AstNode *)ast_arena_alloc(ar, sizeof(struct AstNode));
    n->kind = kind;
    n->type = 0;
    n->op = 0;
    n->ival = 0;
    n->uval = 0;
    n->str_index = -1;
    n->bound_global = 0;
    n->decl_pos = 0;
    n->decl_id = 0;
    n->hides_enum = 0;
    n->rec = 0;
    n->sym = NULL;
    n->sval = NULL;
    n->a = NULL;
    n->b = NULL;
    n->c = NULL;
    n->d = NULL;
    n->list = NULL;
    n->list_len = 0;
    n->list_cap = 0;
    n->aux = NULL;
    n->deferred_types = 0;
    file = g_lex.tok.file[0] ? g_lex.tok.file : (input_name ? input_name : "<input>");
    file_len = strlen(file) + 1;
    n->file = (char *)ast_arena_alloc(ar, file_len);
    memcpy(n->file, file, file_len);
    n->line = g_lex.tok_line;
    n->pos = g_lex.tok_start_pos;
    n->pointee_volatile_mask = 0;
    n->end_file = NULL;
    n->end_line = 0;
    n->height = 0;
    n->function_star = 0;
    n->runtime_row = 0;
    n->ctype = 0;
    return n;
}

#if AST_ROW_DIMS_MAX != MAX_ARRAY_DIMS
#error AST_ROW_DIMS_MAX must equal MAX_ARRAY_DIMS
#endif

/* `rec` fills the padding after `function_star` and `runtime_row` (LP64 hosts). */
#ifdef __LP64__
_Static_assert(sizeof(struct AstNode) == 184, "AstNode must stay 184 bytes");
#endif

/* The bounds and the element type of the array that a node designates, or that
 * it points to. An array with an unknown inner bound, or with a bound above 16
 * bits (no 16-bit target object has one), has no rows. */
struct AstRow {
    int object;     /* the node designates the array */
    int type;       /* of the innermost elements */
    int ndims;
    int dims[AST_ROW_DIMS_MAX];     /* dims[0] is 0 if the length is unknown */
};

static int ast_row(const struct AstNode *n, struct AstRow *row)
{
    int t = n->ctype;

    row->object = ct_kind(t) == CT_ARRAY;
    if (!row->object || ct_count(t) < 0) {  /* an array of run-time length is its address */
        row->object = 0;
        t = ct_target(t);
    }
    for (row->ndims = 0; ct_kind(t) == CT_ARRAY; t = ct_target(t)) {
        int count = ct_count(t);

        if (row->ndims == AST_ROW_DIMS_MAX || count < 0 || count > 65535 ||
            (count == 0 && row->ndims > 0))
            return 0;
        row->dims[row->ndims++] = count;
    }
    row->type = ct_code(t);
    return row->ndims > 0 && type_size(row->type) > 0;
}

/* The bounds of the array that a node designates or points to; 0 without one. */
int ast_row_dims(const struct AstNode *n, int *dims)
{
    struct AstRow row;

    if (n == NULL || !ast_row(n, &row))
        return 0;
    memcpy(dims, row.dims, (size_t)row.ndims * sizeof(*dims));
    return row.ndims;
}

int ast_row_ndims(const struct AstNode *n)
{
    struct AstRow row;

    return n != NULL && ast_row(n, &row) ? row.ndims : 0;
}

/* The type code of the innermost elements of that array; 0 without one. */
int ast_row_type(const struct AstNode *n)
{
    struct AstRow row;

    return n != NULL && ast_row(n, &row) ? row.type : 0;
}

int ast_row_is_object(const struct AstNode *n)
{
    struct AstRow row;

    return n != NULL && ast_row(n, &row) && row.object;
}

int ast_row_is_pointer(const struct AstNode *n)
{
    struct AstRow row;

    return n != NULL && ast_row(n, &row) && !row.object;
}

/* The type of a node if a type code and the bounds of its array do not hold all
 * of it, else 0. */
int ast_table_type(const struct AstNode *n)
{
    return ct_kind(n->ctype) == CT_ARRAY && !ct_is_kept(n->ctype) ? 0 : n->ctype;
}

/* Gives a node its table type. A type that the code holds in full is not kept,
 * unless it is what a pointer with more than two levels leaves: `from` is the
 * operand. */
static void ast_bind_type(struct AstNode *n, int ctype, const struct AstNode *from)
{
    int source = from != NULL ? ast_table_type(from) : 0;

    n->ctype = ct_is_kept(ctype) || ct_kind(ctype) == CT_ARRAY ||
               (ct_kind(ctype) == CT_POINTER && source != 0 && !ct_has_row(source)) ? ctype : 0;
}

static int ast_array_type(int element, const int *dims, int ndims)
{
    int t = ct_from_code(element);

    while (ndims-- > 0)
        t = ct_array(t, dims[ndims]);
    return t;
}

/* The type of a symbol that is an array object, or a pointer to an array (the
 * declared `T (*p)[N]`, an array parameter `T p[M][N]`, or a function returning
 * one, whose dimension table describes the pointed-to array). */
static int ast_symbol_row(const struct Sym *s)
{
    int i;
    int type;

    if (s->dim_count <= 0 || s->dim_count > AST_ROW_DIMS_MAX || s->runtime_stride_name[0] != 0)
        return 0;
    if (s->is_vla)
        return ct_array(ast_array_type(s->type, s->dims + 1, s->dim_count - 1), -1);
    if (s->is_array)
        return ast_array_type(s->type, s->dims, s->dim_count);
    if (type_ptr_depth(s->type) <= 0)
        return 0;
    for (i = 0; i < s->dim_count; ++i)
        if (s->dims[i] <= 0)
            return 0;
    type = type_decay_ptr(s->type);
    if ((type & 15) == TYPE_VOID)
        type = TYPE_CHAR;
    return ct_pointer(ast_array_type(type, s->dims, s->dim_count));
}

/* The entry that a symbol keeps, with the length that its initializer has found. */
static int ast_kept_type(const struct Sym *s)
{
    if (ct_kind(s->ctype) == CT_ARRAY && ct_count(s->ctype) == 0 && s->dim_count > 0)
        return ct_array(ct_target(s->ctype), s->dims[0]);
    return s->ctype;
}

/* The type of a symbol; 0 if neither its entry nor the older fields say it. */
static int ast_symbol_type(const struct Sym *s)
{
    int type;

    if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
        return 0;
    if (ct_is_kept(s->ctype))
        type = ast_kept_type(s);
    else if (s->dim_count > 0 || s->is_array || s->is_vla)
        type = ast_symbol_row(s);
    else
        type = ct_from_code(s->type);
    /* A string sets only the length of a file-scope `char s[]`. */
    if (ct_kind(type) == CT_ARRAY && ct_count(type) == 0 && s->dim_count == 1)
        type = ct_array(ct_target(type), s->array_len);
    return type;
}

static int ast_member_type(const struct FieldDef *field)
{
    int i;
    int bytes;

    if (field == NULL || field->bit_width > 0)
        return 0;
    if (ct_is_kept(field->ctype))
        return field->ctype;
    if (!field->is_array)
        return ct_from_code(field->type);
    if (field->dim_count <= 0)
        return 0;
    /* The struct parser keeps MAX_ARRAY_DIMS bounds; a deeper member has no entry. */
    bytes = field->elem_size;
    for (i = 0; i < field->dim_count; ++i)
        bytes *= field->dims[i];
    return bytes == field->size ? ast_array_type(field->elem_type, field->dims, field->dim_count) : 0;
}

/* The type of an object that its declaration and `*` and `[]` lead to. The name
 * may have found its symbol only after the node was built, so the declaration
 * comes before what the node keeps. 0 if the type is not known. */
int ast_declared_type(const struct AstNode *n)
{
    int type = 0;

    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT)
        type = ast_symbol_type(ast_ident_symbol(n));
    else if (n->kind == AST_COMPOUND_LITERAL)
        type = ast_symbol_type(n->sym);
    else if (n->kind == AST_MEMBER)
        type = ast_member_type(ast_member_field_for_sizeof(n));
    else if (n->kind == AST_INDEX || (n->kind == AST_UNARY && n->op == '*'))
        type = ct_element(ast_declared_type(n->a));
    if (type == 0 && n->kind == AST_INDEX)
        type = ct_element(ast_declared_type(n->b));
    return type != 0 ? type : n->ctype;
}

/* The type code of a pointer that the type table knows. The code of the pointer
 * it came from may have had a level too few. 0 for any other node, and for a
 * pointer to a row. */
int ast_deep_pointer_type(const struct AstNode *n)
{
    return ct_kind(n->ctype) == CT_POINTER && ast_row_ndims(n) == 0 ? ct_code(n->ctype) : 0;
}

int ast_has_table_type(const struct AstNode *n)
{
    return ast_row_ndims(n) != 0 || ast_table_type(n) != 0;
}

void ast_row_bind_ident(struct AstNode *n, const struct Sym *s)
{
    if (s == NULL || s->is_const_value)
        return;
    if (ct_is_kept(s->ctype))
        n->ctype = ast_kept_type(s);
    else
        n->ctype = s->storage != SC_FUNC ? ast_symbol_row(s) : 0;
}

void ast_row_bind_call(struct AstNode *call)
{
    const struct Sym *callee = call->a->kind == AST_IDENT ? call->a->sym : NULL;

    ast_bind_type(call, ct_result(call->a->ctype), NULL);
    if (call->ctype == 0 && callee != NULL && callee->storage == SC_FUNC && !callee->is_array &&
        !callee->is_const_value)
        call->ctype = ast_symbol_row(callee);
}

/* A struct member that is an array object (`s.m`, `p->m`), or a pointer to one. */
void ast_row_bind_field(struct AstNode *n, const struct FieldDef *field)
{
    ast_bind_type(n, ast_member_type(field), NULL);
}

void ast_row_bind_deref(struct AstNode *n)
{
    if (n->a != NULL)
        ast_bind_type(n, ct_element(n->a->ctype), n->a);
    if (n->ctype == 0 && n->kind == AST_INDEX && n->b != NULL && n->b->ctype != 0)
        ast_bind_type(n, ct_element(n->b->ctype), n->b);    /* `1[t]` */
}

void ast_row_bind_address(struct AstNode *n)
{
    if (n->a == NULL)
        return;
    if (ast_row_is_object(n->a) || ast_table_type(n->a) != 0)
        ast_bind_type(n, ct_pointer(n->a->ctype), n->a);
    else if ((n->a->kind == AST_IDENT || n->a->kind == AST_MEMBER) &&
             !ast_expr_is_array_decay(n->a))
        ast_bind_type(n, ct_pointer(ct_from_code(ast_expr_type_for_sizeof(n->a))), NULL);
}

/* An array object decays to a pointer to its first element. */
void ast_row_bind_value(struct AstNode *n, const struct AstNode *from)
{
    ast_bind_type(n, ct_value(from->ctype), from);
}

void ast_row_bind_cast(struct AstNode *cast, int ctype)
{
    ast_bind_type(cast, ctype, NULL);
}

void ast_row_bind_arith(struct AstNode *n)
{
    int left;

    if ((n->op != '+' && n->op != '-') || n->a == NULL || n->b == NULL)
        return;
    if (ast_has_table_type(n->a) && ast_has_table_type(n->b))
        return;
    /* a difference from a pointer whose code holds all of it is an integer */
    left = ast_table_type(n->a);
    if (n->op == '-' && left != 0 && !ct_has_row(left) &&
        (type_ptr_depth(ast_expr_type_for_sizeof(n->b)) > 0 || ast_bound_pointer_type(n->b) != 0))
        return;
    if (ast_has_table_type(n->a))
        ast_row_bind_value(n, n->a);
    else if (n->op == '+')
        ast_row_bind_value(n, n->b);
}

/* The step of the pointer, or of the pointer the array decays to. */
int ast_row_stride(const struct AstNode *n)
{
    struct AstRow row;
    int bytes;
    int i;

    if (n == NULL || !ast_row(n, &row))
        return 0;
    bytes = type_size(row.type);
    for (i = row.object ? 1 : 0; i < row.ndims; ++i)
        bytes *= row.dims[i];
    return bytes;
}

/* Record how deep the expression tree under n is, from its a/b/c operands,
 * so the parser can reject chains that later recursive passes cannot walk
 * within the host stack. */
void ast_note_height(struct AstNode *n)
{
    int h = 0;

    if (n->a != NULL && n->a->height > h)
        h = n->a->height;
    if (n->b != NULL && n->b->height > h)
        h = n->b->height;
    if (n->c != NULL && n->c->height > h)
        h = n->c->height;
    n->height = h + 1;
}

struct AstNode *ast_int_lit(struct AstArena *ar, long value, int type)
{
    struct AstNode *n = ast_new(ar, AST_INT_LIT);
    n->ival = value;
    n->type = type;
    return n;
}

struct AstNode *ast_float_lit(struct AstArena *ar, unsigned long bits, int type)
{
    struct AstNode *n = ast_new(ar, AST_FLOAT_LIT);
    n->uval = bits;
    n->type = type;
    return n;
}

struct AstNode *ast_unary(struct AstArena *ar, int op, struct AstNode *operand,
                          int type)
{
    struct AstNode *n = ast_new(ar, AST_UNARY);
    n->op = op;
    n->a = operand;
    n->type = type;
    ast_note_height(n);
    return n;
}

struct AstNode *ast_binary(struct AstArena *ar, int kind, int op,
                           struct AstNode *lhs, struct AstNode *rhs, int type)
{
    struct AstNode *n = ast_new(ar, kind);
    n->op = op;
    n->a = lhs;
    n->b = rhs;
    n->type = type;
    ast_note_height(n);
    return n;
}

struct AstNode *ast_assign(struct AstArena *ar, int op, struct AstNode *lhs,
                           struct AstNode *rhs, int type)
{
    struct AstNode *n = ast_new(ar, AST_ASSIGN);
    n->op = op;
    n->a = lhs;
    n->b = rhs;
    n->type = type;
    ast_note_height(n);
    return n;
}

struct AstNode *ast_cond(struct AstArena *ar, struct AstNode *cnd,
                         struct AstNode *then_e, struct AstNode *else_e,
                         int type)
{
    struct AstNode *n = ast_new(ar, AST_COND);
    n->a = cnd;
    n->b = then_e;
    n->c = else_e;
    n->type = type;
    ast_note_height(n);
    return n;
}

struct AstNode *ast_cast(struct AstArena *ar, int type, struct AstNode *operand)
{
    struct AstNode *n = ast_new(ar, AST_CAST);
    n->a = operand;
    n->type = type;
    ast_note_height(n);
    return n;
}

struct AstNode *ast_call(struct AstArena *ar, struct AstNode *callee, int type)
{
    struct AstNode *n = ast_new(ar, AST_CALL);
    n->a = callee;
    n->type = type;
    ast_note_height(n);
    return n;
}

void ast_list_push(struct AstArena *ar, struct AstNode *parent,
                   struct AstNode *child)
{
    if (parent->list_len >= parent->list_cap) {
        int newcap;
        struct AstNode **nl;
        int i;
        newcap = (parent->list_cap == 0) ? 4 : parent->list_cap * 2;
        nl = (struct AstNode **)ast_arena_alloc(ar,
                 (size_t)newcap * sizeof(struct AstNode *));
        for (i = 0; i < parent->list_len; i++)
            nl[i] = parent->list[i];
        parent->list = nl;
        parent->list_cap = newcap;
    }
    parent->list[parent->list_len] = child;
    parent->list_len++;
}

char *ast_arena_strdup(struct AstArena *ar, const char *s)
{
    size_t n;
    char *p;
    if (s == NULL)
        return NULL;
    n = strlen(s) + 1;
    p = (char *)ast_arena_alloc(ar, n);
    memcpy(p, s, n);
    return p;
}

/*
 * Like ast_arena_strdup, but copies exactly `len` bytes regardless of any
 * embedded NUL (for a string literal containing a \0 escape) and appends
 * one extra NUL terminator for safety.
 */
char *ast_arena_memdup(struct AstArena *ar, const char *s, int len)
{
    char *p;
    if (s == NULL)
        return NULL;
    p = (char *)ast_arena_alloc(ar, (size_t)len + 1);
    memcpy(p, s, (size_t)len);
    p[len] = 0;
    return p;
}
