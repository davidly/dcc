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
    n->row_type = 0;
    n->row_ndims = 0;
    n->row_object = 0;
    n->runtime_row = 0;
    n->ctype = 0;
    memset(n->row_dims, 0, sizeof(n->row_dims));
    return n;
}

#if AST_ROW_DIMS_MAX != MAX_ARRAY_DIMS
#error AST_ROW_DIMS_MAX must equal MAX_ARRAY_DIMS
#endif

/* `rec` lives in the tail padding: the node does not grow (LP64 hosts). */
#ifdef __LP64__
_Static_assert(sizeof(struct AstNode) == 208, "AstNode must stay 208 bytes");
#endif

/* Store the geometry in the node's narrow fields. An array with an unknown
 * inner dimension, or one whose dimension exceeds 16 bits (no 16-bit target
 * object does), carries no geometry. */
static void ast_row_store(struct AstNode *n, int object, int type, int ndims,
                          const int *dims)
{
    int i;

    n->row_ndims = 0;
    if (ndims <= 0 || ndims > AST_ROW_DIMS_MAX || type_size(type) <= 0)
        return;
    for (i = 0; i < ndims; ++i) {
        if (dims[i] < 0 || dims[i] > 65535 || (i > 0 && dims[i] == 0))
            return;
        n->row_dims[i] = (unsigned short)dims[i];
    }
    n->row_type = type;
    n->row_ndims = (unsigned char)ndims;
    n->row_object = (unsigned char)(object != 0);
}

void ast_row_copy(struct AstNode *n, const struct AstNode *from)
{
    int i;

    if (n->kind != AST_COMPOUND)    /* a line shares its place */
        n->ctype = from->ctype;
    n->row_ndims = from->row_ndims;
    n->row_object = from->row_object;
    n->row_type = from->row_type;
    for (i = 0; i < AST_ROW_DIMS_MAX; ++i)
        n->row_dims[i] = from->row_dims[i];
}

/* Gives a node its table type, and the row that a pointer to an array has. A
 * type that the code and the dimensions hold in full is not kept, unless it is
 * what a pointer with more than two levels leaves: `from` is that of the operand. */
static void ast_row_bind_type(struct AstNode *n, int ctype, int from)
{
    int dims[AST_ROW_DIMS_MAX];
    int row = ct_target(ctype);

    n->ctype = ct_is_kept(ctype) ||
               (ct_kind(ctype) == CT_POINTER && from != 0 && !ct_has_row(from)) ? ctype : 0;
    if (n->ctype == 0 || ct_kind(ctype) != CT_POINTER || ct_kind(row) != CT_ARRAY)
        return;
    if (n->row_ndims == 0)
        ast_row_store(n, 0, ct_code(row), ct_dimensions(row, dims, AST_ROW_DIMS_MAX), dims);
    else    /* the code of a symbol has a level too few for a row of `T **` */
        n->row_type = ct_code(row);
}

/* A symbol that is an array object, or a pointer to an array (the declared
 * `T (*p)[N]`, an array parameter `T p[M][N]`, or a function returning one,
 * whose dimension table describes the pointed-to array). */
static void ast_row_from_sym(struct AstNode *n, const struct Sym *s)
{
    int dims[AST_ROW_DIMS_MAX];
    int i;
    int type;

    if (s == NULL || s->is_const_value || s->dim_count <= 0 ||
        s->dim_count > AST_ROW_DIMS_MAX ||
        s->runtime_stride_name[0] != 0)
        return;
    for (i = 0; i < s->dim_count; ++i)
        dims[i] = s->dims[i];
    if (s->is_vla) {    /* its value is the address of the first row */
        ast_row_store(n, 0, s->type, s->dim_count - 1, dims + 1);
        return;
    }
    if (s->is_array) {
        ast_row_store(n, 1, s->type, s->dim_count, dims);
        return;
    }
    if (type_ptr_depth(s->type) <= 0)
        return;
    type = type_decay_ptr(s->type);
    if ((type & 15) == TYPE_VOID)
        type = TYPE_CHAR;
    for (i = 0; i < s->dim_count; ++i)
        if (dims[i] <= 0)
            return;
    ast_row_store(n, 0, type, s->dim_count, dims);
}

/* The type code of a pointer that the type table knows. The code of the pointer
 * it came from may have had a level too few. 0 for any other node, and for a
 * pointer to a row. */
int ast_deep_pointer_type(const struct AstNode *n)
{
    return ct_kind(n->ctype) == CT_POINTER && n->row_ndims == 0 ? ct_code(n->ctype) : 0;
}

int ast_has_table_type(const struct AstNode *n)
{
    return n->row_ndims != 0 || n->ctype != 0;
}

void ast_row_bind_ident(struct AstNode *n, const struct Sym *s)
{
    if (s != NULL && s->storage != SC_FUNC)
        ast_row_from_sym(n, s);
    if (s != NULL && !s->is_const_value)
        ast_row_bind_type(n, s->ctype, 0);
}

void ast_row_bind_call(struct AstNode *call)
{
    const struct Sym *callee = call->a->kind == AST_IDENT ? call->a->sym : NULL;

    if (callee != NULL && callee->storage == SC_FUNC && !callee->is_array)
        ast_row_from_sym(call, callee);
    ast_row_bind_type(call, ct_result(call->a->ctype), 0);
}

/* A struct member that is an array object (`s.m`, `p->m`), or a pointer to one. */
void ast_row_bind_field(struct AstNode *n, const struct FieldDef *field)
{
    int i;
    int bytes;

    if (field != NULL)
        ast_row_bind_type(n, field->ctype, 0);
    if (field == NULL || !field->is_array || field->bit_width > 0 ||
        field->dim_count <= 0 || field->dim_count > 4)
        return;
    /* The struct parser keeps four bounds; a deeper member's table is short. */
    bytes = field->elem_size;
    for (i = 0; i < field->dim_count; ++i)
        bytes *= field->dims[i];
    if (bytes != field->size)
        return;
    ast_row_store(n, 1, field->elem_type, field->dim_count, field->dims);
}

/* The array object a pointer-to-array designates when dereferenced, or the
 * element row of an array object. */
static int ast_row_element(struct AstNode *n, const struct AstNode *from)
{
    int dims[AST_ROW_DIMS_MAX];
    int i;

    if (from->row_ndims == 0)
        return 0;
    if (!from->row_object) {
        ast_row_copy(n, from);
        n->row_object = 1;
        return 1;
    }
    if (from->row_ndims < 2)
        return 0;
    for (i = 1; i < from->row_ndims; ++i)
        dims[i - 1] = from->row_dims[i];
    ast_row_store(n, 1, from->row_type, from->row_ndims - 1, dims);
    return 1;
}

void ast_row_bind_deref(struct AstNode *n)
{
    if (n->a != NULL) {
        ast_row_element(n, n->a);
        ast_row_bind_type(n, ct_element(n->a->ctype), n->a->ctype);
    }
}

void ast_row_bind_address(struct AstNode *n)
{
    if (n->a == NULL)
        return;
    if (n->a->row_ndims != 0 && n->a->row_object) {
        ast_row_copy(n, n->a);
        n->row_object = 0;
    }
    if (n->a->ctype != 0)
        ast_row_bind_type(n, ct_pointer(n->a->ctype), n->a->ctype);
    else if ((n->a->kind == AST_IDENT || n->a->kind == AST_MEMBER) && !ast_expr_is_array_decay(n->a))
        ast_row_bind_type(n, ct_pointer(ct_from_code(ast_expr_type_for_sizeof(n->a))), 0);
}

/* The pointer an array object decays to: a pointer to its element row. */
static int ast_row_decay(struct AstNode *n, const struct AstNode *from)
{
    if (from->row_ndims == 0)
        return 0;
    if (!from->row_object) {
        ast_row_copy(n, from);
        return 1;
    }
    if (ast_row_element(n, from)) {
        n->row_object = 0;
        return 1;
    }
    return 0;
}

void ast_row_bind_value(struct AstNode *n, const struct AstNode *from)
{
    ast_row_decay(n, from);
    ast_row_bind_type(n, ct_value(from->ctype), from->ctype);
}

void ast_row_bind_cast(struct AstNode *cast, int ctype)
{
    ast_row_bind_type(cast, ctype, 0);
}

void ast_row_bind_arith(struct AstNode *n)
{
    if ((n->op != '+' && n->op != '-') || n->a == NULL || n->b == NULL)
        return;
    if (ast_has_table_type(n->a) && ast_has_table_type(n->b))
        return;
    /* a difference from a pointer whose code holds all of it is an integer */
    if (n->op == '-' && n->a->ctype != 0 && !ct_has_row(n->a->ctype) &&
        (type_ptr_depth(ast_expr_type_for_sizeof(n->b)) > 0 || ast_bound_pointer_type(n->b) != 0))
        return;
    if (ast_has_table_type(n->a))
        ast_row_bind_value(n, n->a);
    else if (n->op == '+')
        ast_row_bind_value(n, n->b);
}

int ast_row_is_object(const struct AstNode *n)
{
    return n != NULL && n->row_ndims != 0 && n->row_object;
}

int ast_row_bytes(const struct AstNode *n)
{
    int bytes;
    int i;

    if (n == NULL || n->row_ndims == 0)
        return 0;
    bytes = type_size(n->row_type);
    for (i = 0; i < n->row_ndims; ++i)
        bytes *= n->row_dims[i];
    return bytes;
}

int ast_row_stride(const struct AstNode *n)
{
    int bytes;
    int i;

    if (n == NULL || n->row_ndims == 0)
        return 0;
    bytes = type_size(n->row_type);
    for (i = n->row_object ? 1 : 0; i < n->row_ndims; ++i)
        bytes *= n->row_dims[i];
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
