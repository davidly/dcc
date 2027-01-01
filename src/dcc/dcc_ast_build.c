/**
 * @file dcc_ast_build.c
 * @brief Parses function tokens into expression and statement ASTs.
 *
 * @par Role
 * Implements recursive-descent expression parsing, statement/block parsing,
 * declaration-span capture/replay, sizeof and callable-result typing, arena initialization, and
 * diagnostic AST dumps. Building may reserve compiler-generated locals, so
 * speculative callers must restore lexer and frame state when discarding a
 * tree.
 *
 * @par Key entry points
 * ast_build_expr(), ast_build_assign_expr(), ast_build_stmt(),
 * ast_replay_decl_span(), ast_scan_decl_span(), ast_call_result_type(), and ast_build_init().
 *
 * @par Boundary
 * This module emits no target code. MIR capture, metadata replay, and retained
 * semantic classifiers consume its trees.
 */
#include "dcc.h"
#include "dcc_ast.h"
#include <string.h>

int g_ast_dump_enabled;
struct AstArena g_ast_arena;

/* Separate arena for declaration-initializer expressions.  Kept distinct from
 * g_ast_arena so that building/emitting an initializer during
 * ast_emit_decl_span (which runs inside the surrounding AST statement walk)
 * never resets the arena still holding that walk's pending nodes. */
struct AstArena g_ast_init_arena;
struct AstArena g_ast_inline_arena;

static int ast_num_text_plain_decimal(const char *s)
{
    const char *p;
    int digits = 0;
    if (s == NULL || *s == '\0')
        return 0;
    for (p = s; *p != '\0'; ++p) {
        if ((*p == 'u' || *p == 'U') && p[1] == '\0')
            break;
        if (*p < '0' || *p > '9')
            return 0;
        digits++;
    }
    if (digits == 0)
        return 0;
    if (s[0] == '0' && digits > 1)
        return 0;
    return 1;
}

struct FieldDef *ast_member_field_for_sizeof(const struct AstNode *n);
int ast_null_pointer_const(const struct AstNode *n);

static int ast_expr_is_null_pointer_constant(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    if (n->kind == AST_INT_LIT && n->ival == 0)
        return 1;
    if (n->kind == AST_UNARY && n->op == '+')
        return ast_expr_is_null_pointer_constant(n->a);
    return 0;
}

int ast_expr_is_array_decay(const struct AstNode *n)
{
    struct Sym *s;
    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT) {
        s = ast_ident_symbol(n);
        return s != NULL && s->is_array;
    }
    if (n->kind == AST_MEMBER) {
        struct FieldDef *fd = ast_member_field_for_sizeof(n);
        return fd != NULL && fd->is_array;
    }
    return 0;
}

static int ast_expr_is_function_designator(const struct AstNode *n)
{
    struct Sym *s;
    if (n == NULL || n->kind != AST_IDENT)
        return 0;
    s = ast_ident_symbol(n);
    return s != NULL && s->storage == SC_FUNC;
}

struct FieldDef *ast_member_field_for_sizeof(const struct AstNode *n)
{
    struct Sym *s;
    int base_type = 0;
    int sid;

    if (n == NULL || n->kind != AST_MEMBER || n->sval == NULL || n->a == NULL)
        return NULL;
    if (n->op == TOK_ARROW)
        base_type = type_decay_ptr(ast_expr_type_for_sizeof(n->a));
    else
        base_type = ast_expr_type_for_sizeof(n->a);
    if (base_type == 0 && n->a->kind == AST_IDENT) {
        s = ast_ident_symbol(n->a);
        if (s != NULL)
            base_type = (n->op == TOK_ARROW) ? type_decay_ptr(s->type) : s->type;
    }
    sid = base_struct_id_from_type(base_type);
    return find_field_def(sid, n->sval);
}

static int ast_index_root_and_count(const struct AstNode *n,
                                    const struct AstNode **root);
static int ast_block_enum_value(const char *name, long *value);
static int ast_span_enum_value(const char *name, long pos, long *value);
static int replayed_enum_value(long pos, long *value);
static int ast_block_enum_floor;
static int ast_block_decl_hides(const char *name);
static int ast_block_decl_is_array(const char *name);
static int ast_block_decl_value_type(const char *name);
struct DeclBinding;
static const struct DeclBinding *ast_block_decl_find(const char *name);
static int ast_expr_is_array_row(const struct AstNode *n);

struct Sym *ast_ident_symbol(const struct AstNode *n)
{
    const struct AstBoundDecl *bound = ast_bind_decl(n->decl_id);
    struct Sym *symbol;

    if (bound != NULL)
        return (struct Sym *)&bound->view;
    symbol = find_sym(n->sval);

    if (n->decl_pos != 0 && symbol != NULL && symbol->s3p1_pos != n->decl_pos)
        symbol = NULL; /* its declaration is not replayed yet */
    return s3p1_ident_sym(n, symbol);
}

int ast_ident_enum_index(const struct AstNode *n)
{
    return n->hides_enum ? -1 : find_enum_const(n->sval);
}

int ast_call_result_type(const struct AstNode *n)
{
    const struct Sym *prototype = ast_indirect_call_proto_sym(n);
    if (prototype != NULL) {
        if (prototype->storage == SC_FUNC)
            return prototype->type;
        if (prototype->funcptr_return_type != 0)
            return prototype->funcptr_return_type;
        return type_decay_ptr(prototype->type);
    }
    if (n != NULL && n->type != 0)
        return n->type;
    bind_stat("A12.call_result_int");
    return TYPE_INT;
}

int ast_promoted_operand_type(const struct AstNode *n)
{
    int type;

    /* `(x, bf)` has the value of its right operand, bit-field rule and all. */
    while (n != NULL && n->kind == AST_COMMA)
        n = n->b;
    type = n != NULL && n->type != 0
        ? n->type : ast_expr_type_for_sizeof(n);
    if (n != NULL && n->kind == AST_MEMBER) {
        struct FieldDef *field = ast_member_field_for_sizeof(n);
        /* A signed bit-field, and an unsigned bit-field whose complete range
         * fits in the target's 16-bit signed int, promotes to int.  An
         * explicit cast is an AST_CAST and deliberately bypasses this rule. */
        if (field != NULL && field->bit_width > 0 &&
            (!(field->type & TYPE_UNSIGNED) || field->bit_width <= 15))
            return TYPE_INT;
    }
    return promote_int_type(type);
}

/* sizeof yields size_t: unsigned int on this target, for constant and
 * runtime (VLA) operands alike. */
static int ast_sizeof_result_type(const struct AstNode *n)
{
    (void)n;
    return TYPE_INT | TYPE_UNSIGNED;
}

/* The pointer type of an array or pointer local that the build still leaves to
 * its name, or of that plus or minus an integer, read from its bound
 * declaration; 0 for any other operand. */
int ast_bound_pointer_type(const struct AstNode *n)
{
    const struct AstBoundDecl *bound;

    if (n->kind != AST_BINARY && (n->kind != AST_IDENT || n->sym != NULL))
        return 0;
    bound = ast_bind_decl(n->decl_id);
    if (bound == NULL || bound->view.dim_count > 1)
        return 0;
    if (bound->view.is_array || bound->view.is_vla)
        return type_add_ptr(bound->view.type);
    return type_ptr_depth(bound->view.type) > 0 ? bound->view.type : 0;
}

/* The bound pointer a new sum or difference steps, 0 if none. The node keeps it
 * because a walk of the operands at every level would be cubic in a chain. */
static int ast_stepped_decl_id(const struct AstNode *n)
{
    int left = ast_bound_pointer_type(n->a);

    if (n->op == '+')
        return left != 0 ? n->a->decl_id
             : ast_bound_pointer_type(n->b) != 0 ? n->b->decl_id : 0;
    if (n->op != '-' || left == 0 || ast_bound_pointer_type(n->b) != 0 ||
        type_ptr_depth(ast_expr_type_for_sizeof(n->b)) > 0)
        return 0;
    return n->a->decl_id;
}

/* Whether ast_expr_type_for_sizeof() names the elements of n, an array or a row. */
static int ast_type_names_elements(const struct AstNode *n)
{
    return ast_expr_is_array_decay(n) || ast_expr_is_array_row(n) ||
           (ast_row_is_object(n) && (n->kind == AST_UNARY || n->kind == AST_INDEX));
}

/* The type of n as a value: an array or a row decays to a pointer. */
static int ast_expr_value_type(const struct AstNode *n)
{
    int type = ast_expr_type_for_sizeof(n);

    return ast_type_names_elements(n) ? type_add_ptr(type) : type;
}

int ast_expr_type_for_sizeof(const struct AstNode *n)
{
    struct Sym *s;
    const struct AstNode *root;
    int index_count;
    int lt;
    int rt;
    struct FieldDef *fd;

    if (n == NULL)
        return 0;
    /* A pointer to a row knows its type; the type of a pointer to a pointer
     * to it may have lost a level. */
    if ((n->kind == AST_UNARY || n->kind == AST_INDEX) && n->row_ndims != 0 && !n->row_object)
        return type_add_ptr(n->row_type);
    if ((n->kind == AST_UNARY || n->kind == AST_INDEX) && ast_deep_pointer_type(n) != 0)
        return ast_deep_pointer_type(n);
    switch (n->kind) {
    case AST_INT_LIT:
        return n->type ? n->type : TYPE_INT;
    case AST_FLOAT_LIT:
        return TYPE_FLOAT;
    case AST_STR_LIT:
        return TYPE_CHAR | TYPE_PTR;
    case AST_IDENT:
        /* Prefer the symbol resolved at parse time (n->sym, set in p_primary)
         * over a fresh name lookup: this function also runs during MIR
         * lowering's AST-walk fallback, which happens after the whole
         * function has been parsed - by then a nested block's locals are
         * already out of scope (find_local truncates on block exit), so a
         * name-based find_sym here would wrongly report "not found" for a
         * still-live nested-block local and silently fall back to TYPE_INT. */
        s = n->sym != NULL ? n->sym : ast_ident_symbol(n);
        if (s == NULL && n->type != 0)
            return n->type;
        if (s == NULL) {
            bind_stat("A5.ident_type_int");
            return TYPE_INT;
        }
        return s->type;
    case AST_INDEX:
        /* A row names its elements by their type; so does a row of rows. */
        if (n->a != NULL && n->a->row_ndims != 0)
            return n->a->row_type;
        index_count = ast_index_root_and_count(n, &root);
        if (root != NULL && root->kind == AST_IDENT) {
            s = ast_ident_symbol(root);
            if (s != NULL &&
                ((s->is_array && s->dim_count == index_count) ||
                 (!s->is_array && type_ptr_depth(s->type) > 0 &&
                  s->dim_count + 1 == index_count)))
                return s->is_array ? s->type : type_decay_ptr(s->type);
        }
        if (root != NULL && root->kind == AST_MEMBER) {
            fd = ast_member_field_for_sizeof(root);
            if (fd != NULL && fd->is_array && fd->dim_count == index_count)
                return fd->elem_type;
        }
        lt = ast_expr_type_for_sizeof(n->a);
        if (n->a != NULL && n->a->kind == AST_IDENT) {
            s = ast_ident_symbol(n->a);
            if (s != NULL && s->is_array)
                return s->type;
        }
        /* An integer literal subscript kept in front (`0[array]`) types as
         * the element of the array or pointer behind it. */
        if (n->a != NULL && n->a->kind == AST_INT_LIT && n->b != NULL) {
            lt = ast_expr_type_for_sizeof(n->b);
            if (n->b->kind == AST_IDENT) {
                s = ast_ident_symbol(n->b);
                if (s != NULL && s->is_array)
                    return s->type;
            }
            if (type_ptr_depth(lt) > 0)
                return type_decay_ptr(lt);
            return TYPE_INT;
        }
        /* n->a is a struct/union array FIELD (`f.arr[i]` / `p->arr[i]`):
         * the AST_MEMBER case above already returns fd->elem_type for an
         * array field - i.e. lt here is already arr[i]'s own type, not
         * "the type of arr as a whole" - so it must not be decayed again
         * the way a genuinely pointer-valued n->a would be below. Missing
         * this case for AST_MEMBER (unlike the AST_IDENT case just above,
         * which already avoids the same double-decay for a plain array
         * variable) silently dropped a pointer level for any struct field
         * declared as a pointer ARRAY (`struct Foo *arr[N];`): elem_type
         * is one-pointer-deep, type_decay_ptr then dropped it to zero,
         * so `p = f.arr[0];` looked like an int-to-pointer assignment. */
        if (n->a != NULL && n->a->kind == AST_MEMBER) {
            struct FieldDef *fd = ast_member_field_for_sizeof(n->a);
            if (fd != NULL && fd->is_array)
                return lt;
        }
        if (type_ptr_depth(lt) > 0)
            return type_decay_ptr(lt);
        return lt;
    case AST_MEMBER:
        fd = ast_member_field_for_sizeof(n);
        if (fd == NULL)
            return 0;
        return fd->is_array ? fd->elem_type : fd->type;
    case AST_UNARY:
        if (n->op == '*' && n->a != NULL && n->a->row_ndims != 0)
            return n->a->row_type;
        lt = ast_expr_type_for_sizeof(n->a);
        if (n->op == '*') {
            /* An array names its elements by their type already. */
            if (ast_expr_is_array_decay(n->a))
                return lt;
            lt = type_decay_ptr(lt);
            return (lt & 15) == TYPE_VOID && type_ptr_depth(lt) == 0 ? TYPE_CHAR : lt;
        }
        if (n->op == '&')
            return type_add_ptr(lt);
        if (n->op == '!')
            return TYPE_INT;
        if (n->op == '-' || n->op == '~' || n->op == '+')
            return ast_promoted_operand_type(n->a);
        /* An update has the type of its operand. */
        return n->op == TOK_INC || n->op == TOK_DEC ? lt : promote_int_type(lt);
    case AST_POSTFIX:
        return ast_expr_type_for_sizeof(n->a);
    case AST_CAST:
        return n->type;
    case AST_BINARY:
    {
        int lhs_pointer;
        int rhs_pointer;

        lt = ast_expr_type_for_sizeof(n->a);
        rt = ast_expr_type_for_sizeof(n->b);
        if (n->op == '<' || n->op == '>' || n->op == TOK_LE || n->op == TOK_GE ||
            n->op == TOK_EQ || n->op == TOK_NE)
            return TYPE_INT;
        if (n->op == TOK_SHL || n->op == TOK_SHR)
            return ast_promoted_operand_type(n->a);

        lhs_pointer = type_ptr_depth(lt) > 0 || ast_type_names_elements(n->a);
        rhs_pointer = type_ptr_depth(rt) > 0 || ast_type_names_elements(n->b);
        if (n->op == '-' && (lhs_pointer || ast_bound_pointer_type(n->a) != 0) &&
            (rhs_pointer || ast_bound_pointer_type(n->b) != 0))
            return TYPE_INT;
        if ((n->op == '+' || n->op == '-') && lhs_pointer)
            return ast_type_names_elements(n->a) ? type_add_ptr(lt) : lt;
        if (n->op == '+' && rhs_pointer)
            return ast_type_names_elements(n->b) ? type_add_ptr(rt) : rt;
        return common_arith_type(ast_promoted_operand_type(n->a),
                                 ast_promoted_operand_type(n->b));
    }
    case AST_LOGAND:
    case AST_LOGOR:
        return TYPE_INT;
    case AST_ASSIGN:
        return ast_expr_type_for_sizeof(n->a);
    case AST_COND:
        lt = ast_expr_value_type(n->b);
        rt = ast_expr_value_type(n->c);
        /* Two arms of one struct type: the conditional has that struct type. */
        if (type_is_struct_object(lt) && same_struct_type(lt, rt))
            return lt;
        if (type_is_float(lt) || type_is_float(rt))
            return TYPE_FLOAT;
        if (type_ptr_depth(lt) > 0)
            return lt;
        if (type_ptr_depth(rt) > 0)
            return rt;
        return common_arith_type(ast_promoted_operand_type(n->b),
                                 ast_promoted_operand_type(n->c));
    case AST_COMMA:
        return ast_expr_value_type(n->b);
    case AST_CALL:
        return ast_call_result_type(n);
    case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
        return ast_sizeof_result_type(n);
    default:
        return n->type;
    }
}

static int ast_index_root_and_count(const struct AstNode *n,
                                    const struct AstNode **root)
{
    int count = 0;

    while (n != NULL && n->kind == AST_INDEX) {
        ++count;
        n = n->a;
    }
    if (root != NULL)
        *root = n;
    return count;
}

static int ast_expr_is_array_row(const struct AstNode *n)
{
    const struct AstNode *root;
    int index_count;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    index_count = ast_index_root_and_count(n, &root);
    if (root != NULL && root->kind == AST_IDENT) {
        struct Sym *s = ast_ident_symbol(root);
        if (s == NULL)
            return 0;
        if (s->is_array)
            return s->dim_count > index_count;
        return type_ptr_depth(s->type) > 0 && s->dim_count >= index_count;
    }
    if (root != NULL && root->kind == AST_MEMBER) {
        struct FieldDef *fd = ast_member_field_for_sizeof(root);
        return fd != NULL && fd->is_array && fd->dim_count > index_count;
    }
    return 0;
}

/*
 * Descend an rvalue's base chain - through subscripts, member selections
 * (. and ->) and pointer dereferences - to the identifier its value derives
 * from, and report whether that identifier is absent from the symbol table.
 * Such a base is a local declared in an inner block whose scope AST-build has
 * not entered (nested-block locals register only when emitted), so the whole
 * expression's type is unknowable here.  Enum constants are excluded: they
 * carry a known int type and must keep the precise E0920 diagnostic.
 */
static int ast_expr_base_ident_unresolved(const struct AstNode *n)
{
    int deref_op = 0;

    while (n != NULL) {
        switch (n->kind) {
        case AST_MEMBER:
            /* `(&x)->m` reads member m of x itself. */
            if (n->a != NULL && n->a->kind == AST_UNARY && n->a->op == '&')
                n = n->a;
            n = n->a;
            break;
        case AST_INDEX:
        case AST_POSTFIX:
            n = n->a;
            break;
        case AST_ASSIGN:
            /* A chained assignment `a = y->b2` yields a's value/type (see
             * ast_value_is_plain_int's AST_ASSIGN case), so its base
             * identifier is the assignment's own lhs. */
            n = n->a;
            break;
        case AST_UNARY:
            if (n->op != '*' && n->op != TOK_INC && n->op != TOK_DEC)
                return 0;
            deref_op = n->op == '*';
            /* `*&x` reads x itself. */
            if (n->op == '*' && n->a != NULL && n->a->kind == AST_UNARY &&
                n->a->op == '&' && n->a->a != NULL &&
                n->a->a->kind == AST_IDENT)
                n = n->a;
            n = n->a;
            if (deref_op && n != NULL && n->kind == AST_BINARY &&
                (n->op == '+' || n->op == '-')) {
                /* `*(p + k)` reads through the pointer or array base. */
                if (ast_expr_base_ident_unresolved(n->a))
                    return 1;
                n = n->op == '+' ? n->b : NULL;
            }
            break;
        case AST_IDENT:
            if (n->type == 0 && ast_ident_symbol(n) == NULL && ast_ident_enum_index(n) < 0) {
                bind_stat("A2.base_unresolved");
                return 1;
            }
            return 0;
        default:
            return 0;
        }
    }
    return 0;
}

static int ast_expr_is_pointer_assignment_rhs(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    if (n->kind == AST_COMMA)   /* (i, 0) is no null pointer constant */
        return !ast_expr_is_null_pointer_constant(n->b) &&
               ast_expr_is_pointer_assignment_rhs(n->b);
    if (ast_expr_is_null_pointer_constant(n) || ast_row_is_object(n))
        return 1;
    /*
     * When the value derives from an identifier not yet in the symbol table
     * - a bare reference, or a subscript/member/deref rooted on one - that
     * identifier is a declaration from an inner block whose scope AST-build
     * has not entered (nested-block locals only register when emitted).  Its
     * type is not knowable here, so ast_expr_type_for_sizeof would wrongly
     * default it to int.  Do not treat that as an integer-to-pointer
     * assignment; a genuinely undeclared identifier is diagnosed later.
     */
    if (ast_expr_base_ident_unresolved(n)) {
        bind_stat("A6.unresolved_rhs");
        return 1;
    }
    /* AST validation runs before nested-block declarations have entered the
     * active symbol table.  Preserve that uncertainty through pointer
     * arithmetic as well: `p[i] = local_ptr + 1` is otherwise inferred as
     * integer arithmetic solely because local_ptr temporarily defaults to
     * int here.  The later scoped build still diagnoses a genuinely
     * undeclared identifier. */
    if (n->kind == AST_BINARY && (n->op == '+' || n->op == '-') &&
        (ast_expr_base_ident_unresolved(n->a) ||
         (n->op == '+' && ast_expr_base_ident_unresolved(n->b)))) {
        bind_stat("A6.unresolved_arith");
        return 1;
    }
    if (type_ptr_depth(ast_expr_type_for_sizeof(n)) > 0)
        return 1;
    if (ast_expr_is_array_decay(n) || ast_expr_is_array_row(n) ||
        ast_expr_is_function_designator(n))
        return 1;
    if (n->kind == AST_COND)
        return ast_expr_is_pointer_assignment_rhs(n->b) ||
               ast_expr_is_pointer_assignment_rhs(n->c);
    return 0;
}

int ast_sizeof_expr_value(const struct AstNode *n)
{
    struct Sym *s;
    struct FieldDef *fd;
    const struct AstNode *root;
    int index_count;
    int total;
    int t;

    if (n == NULL)
        return 0;
    if (ast_row_is_object(n) && ast_row_bytes(n) > 0)
        return ast_row_bytes(n);
    if (ast_deep_pointer_type(n) != 0 && n->kind != AST_IDENT && n->kind != AST_MEMBER)
        return 2;
    switch (n->kind) {
    case AST_IDENT:
        s = ast_ident_symbol(n);
        if (s != NULL && s->is_array) {
            total = sym_array_total_elems(s);
            if (total <= 0)
                total = 1;
            return type_size(s->type) * total;
        }
        break;
    case AST_STR_LIT:
        return ((int)n->uval + 1) * (n->ival ? 2 : 1);
    case AST_COMPOUND_LITERAL:
        if (n->sym != NULL && n->sym->size > 0)
            return n->sym->size;
        break;
    case AST_UNARY:
        index_count = 0;
        for (root = n; root != NULL && root->kind == AST_UNARY && root->op == '*'; root = root->a)
            ++index_count;
        s = root != NULL && root->kind == AST_IDENT ? ast_ident_symbol(root) : NULL;
        if (s != NULL && s->is_vla && s->dim_count > index_count)
            return type_size(s->type) * sym_array_elems_from_level(s, index_count);
        if (s != NULL && s->is_vla && s->dim_count == index_count)
            return type_size(s->type);
        break;
    case AST_INDEX:
        index_count = ast_index_root_and_count(n, &root);
        if (root != NULL &&
            (root->kind == AST_IDENT || root->kind == AST_COMPOUND_LITERAL)) {
            s = root->kind == AST_IDENT ? ast_ident_symbol(root) : root->sym;
            if (s != NULL && s->is_array) {
                total = sym_array_elems_from_level(s, index_count);
                if (total <= 0)
                    total = 1;
                return type_size(s->type) * total;
            }
        }
        if (root != NULL && root->kind == AST_MEMBER) {
            fd = ast_member_field_for_sizeof(root);
            /* A partially indexed array member is a row: its size is the
             * element size times the product of the remaining dimensions. */
            if (fd != NULL && fd->is_array && index_count < fd->dim_count) {
                total = field_array_elems_from_level(fd, index_count);
                if (total <= 0)
                    total = 1;
                return fd->elem_size * total;
            }
        }
        break;
    case AST_MEMBER:
        fd = ast_member_field_for_sizeof(n);
        if (fd != NULL && fd->is_array)
            return fd->size;
        break;
    default:
        break;
    }
    t = ast_expr_type_for_sizeof(n);
    return type_size(t);
}

/* The first name in a sizeof operand that has no declaration, whose size would
 * be taken for that of an int; NULL when there is none. */
const struct AstNode *ast_undeclared_ident(const struct AstNode *n)
{
    const struct AstNode *found = NULL;
    int i;

    if (n == NULL || n->kind == AST_SIZEOF_EXPR || n->kind == AST_SIZEOF_TYPE)
        return NULL;
    if (n->kind == AST_IDENT)
        return n->type == 0 && ast_ident_symbol(n) == NULL && ast_ident_enum_index(n) < 0
                   ? n : NULL;
    if (n->kind != AST_CALL)
        found = ast_undeclared_ident(n->a);
    if (found == NULL)
        found = ast_undeclared_ident(n->b);
    if (found == NULL)
        found = ast_undeclared_ident(n->c);
    if (found == NULL)
        found = ast_undeclared_ident(n->d);
    for (i = 0; found == NULL && i < n->list_len; ++i)
        found = ast_undeclared_ident(n->list[i]);
    return found;
}

struct Sym *ast_sizeof_whole_vla_sym(const struct AstNode *n)
{
    struct Sym *s;

    if (n == NULL || n->kind != AST_IDENT)
        return NULL;
    s = ast_ident_symbol(n);
    if (s == NULL || !s->is_vla)
        return NULL;
    return s;
}

static void ast_skip_braced_initializer(void)
{
    int depth;

    depth = 0;
    do {
        if (g_lex.tok.kind == TOK_EOF)
            break;
        if (g_lex.tok.kind == '{')
            depth++;
        else if (g_lex.tok.kind == '}')
            depth--;
        next_token();
    } while (depth > 0);
}

static struct AstNode *ast_build_compound_literal(struct AstArena *ar, int type,
                                                  int size, const int *dims,
                                                  int dim_count)
{
    struct AstNode *n;
    struct AstCompoundLitSpan *sp;

    sp = (struct AstCompoundLitSpan *)ast_arena_alloc(ar, sizeof(struct AstCompoundLitSpan));
    sp->posi = g_lex.posi;
    sp->tok_start_pos = g_lex.tok_start_pos;
    sp->line_no = g_lex.line_no;
    sp->tok_line = g_lex.tok_line;
    sp->tok = g_lex.tok;

    n = ast_new(ar, AST_COMPOUND_LITERAL);
    n->type = type;
    n->sym = add_compound_literal_local(type, size, dims, dim_count);
    n->aux = sp;
    n->line = sp->tok_line;

    ast_skip_braced_initializer();
    return n;
}

static struct Sym *ast_add_struct_return_member_temp(struct AstArena *ar,
                                                     const struct AstNode *base)
{
    struct Sym *fn;
    struct Sym *tmp;
    struct Sym *copy;
    char name[64];
    int bytes;

    if (base == NULL || base->kind != AST_CALL || base->a == NULL ||
        base->a->kind != AST_IDENT)
        return NULL;
    fn = ast_called_symbol(base->a);
    if (fn == NULL || fn->storage != SC_FUNC || !type_is_struct_object(fn->type))
        return NULL;

    bytes = type_size(fn->type);
    if (bytes <= 0)
        bytes = 2;
    sprintf(name, "#sret%d", g_frame.nlocals);
    tmp = add_local_alloc(name, fn->type, bytes);
    copy = (struct Sym *)ast_arena_alloc(ar, sizeof(*copy));
    memcpy(copy, tmp, sizeof(*copy));
    return copy;
}

/* Forward declarations (mutually recursive grammar). */
static struct AstNode *p_assign(struct AstArena *ar);

/* Copy the current token's text into the arena. */
static char *cur_text(struct AstArena *ar)
{
    return ast_arena_strdup(ar, g_lex.tok.text);
}

/* A va_list cursor must be a modifiable pointer lvalue (`ap`, `*q`, `s.ap`,
 * `aps[i]`, `p->ap`).  A cursor rooted on a nested-block local has no type
 * yet; the gate declines it as it does any such operand. */
static int ast_va_cursor_check(const struct AstNode *c, const char *builtin)
{
    char msg[80];

    if (c == NULL)
        return 0;
    if (c->kind != AST_IDENT && c->kind != AST_MEMBER &&
        c->kind != AST_INDEX && !(c->kind == AST_UNARY && c->op == '*')) {
        sprintf(msg, "%s needs a va_list lvalue", builtin);
        error_here(msg);
        return 0;
    }
    if (ast_expr_base_ident_unresolved(c))
        return 1;
    if (ast_expr_is_array_decay(c) ||
        type_ptr_depth(ast_expr_type_for_sizeof(c)) != 1) {
        sprintf(msg, "%s needs an object of type va_list", builtin);
        error_here(msg);
        return 0;
    }
    return 1;
}

/* Number of `*&x` pairs p_unary_operand has cancelled for a named object;
 * va_start compares it around its second operand, which must be spelt as a
 * bare identifier. */
static unsigned ast_deref_address_folds;

/* `__va_start(ap, last)`, `__va_arg(ap, type)`, `__va_end(ap)` and
 * `__va_copy(dst, src)`, the builtins behind <stdarg.h>. */
static struct AstNode *ast_build_va_builtin(struct AstArena *ar, int kind,
                                            const char *builtin)
{
    struct AstNode *n = ast_new(ar, kind);
    unsigned folds;

    next_token();
    if (g_lex.tok.kind != '(') {
        error_here("'(' expected");
        return NULL;
    }
    next_token();
    n->a = p_assign(ar);
    if (n->a == NULL || !ast_va_cursor_check(n->a, builtin))
        return NULL;
    n->type = TYPE_VOID;
    if (kind == AST_VA_START || kind == AST_VA_COPY) {
        expect(',');
        folds = ast_deref_address_folds;
        n->b = p_assign(ar);
        if (n->b == NULL)
            return NULL;
        if (kind == AST_VA_START &&
            (n->b->kind != AST_IDENT || ast_deref_address_folds != folds)) {
            error_here("va_start needs the last named parameter");
            return NULL;
        }
        if (kind == AST_VA_COPY && !ast_va_cursor_check(n->b, builtin))
            return NULL;
    } else if (kind == AST_VA_ARG) {
        int cty;
        int csz;
        int dims[MAX_ARRAY_DIMS];

        expect(',');
        if (parse_type_name_dimensions(&cty, &csz, dims) > 0) {
            error_here("va_arg cannot fetch an array");
            return NULL;
        }
        if (cty == TYPE_VOID) {
            error_here("va_arg cannot fetch void");
            return NULL;
        }
        n->type = cty;
    }
    expect(')');
    ast_note_height(n);
    return n;
}

/* The type, as a value, of an identifier that names a declaration of a block or
 * for-init still being built: its bound declaration's, or in a build that does
 * not bind, the one its span recorded. 0 if unknown. */
static int ast_pending_ident_type(const struct AstNode *n, int binding)
{
    const struct AstBoundDecl *bound = ast_bind_decl(n->decl_id);

    if (bound == NULL) {
        if (ast_block_decl_find(n->sval) == NULL && !n->hides_enum &&
            find_enum_const(n->sval) >= 0)
            return TYPE_INT;
        return binding ? 0 : ast_block_decl_value_type(n->sval);
    }
    if (bound->view.is_vla)
        return ast_bound_pointer_type(n);
    if (bound->view.is_array)
        return ast_bound_pointer_type(n);
    return bound->view.type;
}

/* The first token after a run of '(' that open primary expressions, and the
 * length of that run. */
static long s_paren_pos = -1;
static int s_paren_run;

/* MIR names a block function and the object it hides alike. Only a call, `f(x)`
 * or `(f)(x)`, tells them apart, and not one that hides an outer block's
 * pointer or that is of the printf family, whose conversions go by name. */
static int ast_hidden_name_is_ambiguous(const char *name, const struct Sym *hidden,
                                        int outer_block)
{
    LexState at = lex_save();
    int parens = g_lex.tok_start_pos == s_paren_pos ? s_paren_run : 0;
    int is_call;

    do
        next_token();
    while (g_lex.tok.kind == ')' && parens-- > 0);
    is_call = g_lex.tok.kind == '(';
    lex_restore(&at);
    return !is_call || (outer_block && (type_ptr_depth(hidden->type) > 0 ||
                                        asm_printf_family_fmt_arg_index(name) >= 0));
}

static struct AstNode *p_primary(struct AstArena *ar)
{
    const struct Sym *outer;
    struct AstNode *n;

    switch (g_lex.tok.kind) {
    case TOK_NUM:
    case TOK_CHARLIT:
        {
            long v;
            unsigned long uv = 0;
            int ty;
            int is_long;
            if (g_lex.tok.kind == TOK_NUM) {
                /* Use cf_parse_integer_literal_bits, not strtoul, and
                 * classify on uv (the literal's raw 32-bit unsigned bit
                 * pattern), not v: on a host where long is only 32 bits
                 * (MSVC), a constant needing the full unsigned 32-bit
                 * range (e.g. 4294967295) wraps negative when narrowed
                 * into a 32-bit signed long, so neither "v > 0xffff" nor
                 * "v < -32768" would be true - silently misclassifying a
                 * genuinely 32-bit constant as a 16-bit int and
                 * truncating it throughout codegen. A 64-bit host long
                 * (Linux/macOS) never wraps here, so this is a no-
                 * behavior-change there. Same hazard already fixed in
                 * cf_parse_primary (dcc_fold.c) and emit_init_numeric
                 * (dcc_data.c); this AST-building path had been missed. */
                uv = cf_parse_integer_literal_bits(g_lex.tok.text);
                v = (long)uv;
            } else {
                v = g_lex.tok.val;
            }
            /* Mirror gen_primary's literal classification so the codegen
             * walker can reproduce its emit exactly. */
            is_long = (g_lex.tok.kind == TOK_NUM)
                ? (uv > 0xffffUL || g_tok_long_suffix)
                : (v > 0xffffL || v < -32768L);
            ty = is_long ? TYPE_LONG : TYPE_INT;
            if (g_lex.tok.kind == TOK_NUM && g_tok_unsigned_suffix)
                ty |= TYPE_UNSIGNED;
            n = ast_int_lit(ar, v, ty);
            if (g_lex.tok.kind == TOK_CHARLIT)
                n->uval = AST_INT_UVAL_CHARLIT;
            else if (ast_num_text_plain_decimal(g_lex.tok.text))
                n->uval = AST_INT_UVAL_PLAIN_DECIMAL;
            next_token();
            return n;
        }
    case TOK_FLOATLIT:
        n = ast_float_lit(ar, parse_float_literal_bits(g_lex.tok.text), TYPE_FLOAT);
        next_token();
        return n;
    case TOK_STR:
    case TOK_WSTR:
        {
            /* Concatenate adjacent string literals exactly like gen_primary;
             * this also advances the lexer past every piece.  Interning is a
             * codegen side effect, so it is deferred to the walker (the build
             * must stay free of codegen side effects); ival carries is_wide,
             * uval carries the true byte length (may exceed strlen(sval) if
             * the literal has an embedded \0 escape). */
            int is_wide = 0;
            int litlen = 0;
            char *lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
            n = ast_new(ar, AST_STR_LIT);
            n->sval = ast_arena_memdup(ar, lit, litlen);
            n->ival = is_wide;
            n->uval = (unsigned long)litlen;
            n->type = TYPE_CHAR | TYPE_PTR;
            free(lit);
            return n;
        }
    case TOK_ID:
        if (!strcmp(g_lex.tok.text, "__offsetof")) {
            long v = parse_offsetof_value();
            return ast_int_lit(ar, v, TYPE_INT);
        }
        if (!strcmp(g_lex.tok.text, "__va_start"))
            return ast_build_va_builtin(ar, AST_VA_START, "va_start");
        if (!strcmp(g_lex.tok.text, "__va_arg"))
            return ast_build_va_builtin(ar, AST_VA_ARG, "va_arg");
        if (!strcmp(g_lex.tok.text, "__va_end"))
            return ast_build_va_builtin(ar, AST_VA_END, "va_end");
        if (!strcmp(g_lex.tok.text, "__va_copy"))
            return ast_build_va_builtin(ar, AST_VA_COPY, "va_copy");
        /* C99's predefined __func__ identifier (and GCC's older, widely used
         * __FUNCTION__ spelling) behaves as though each
         * function body began with a static character array initialized to
         * that function's source name.  Dcc already interns string literals
         * for the duration of the translation unit, so represent its value
         * with the same AST node.  g_current_compiling_func is set before all
         * scan and emission passes over the body and contains the source name
         * (assembly-name truncation is applied separately). */
        if ((!strcmp(g_lex.tok.text, "__func__") ||
             !strcmp(g_lex.tok.text, "__FUNCTION__")) &&
            g_current_compiling_func[0] != 0) {
            int len = (int)strlen(g_current_compiling_func);

            n = ast_new(ar, AST_STR_LIT);
            n->sval = ast_arena_memdup(ar, g_current_compiling_func, len);
            n->ival = 0;
            n->uval = (unsigned long)len;
            n->type = TYPE_CHAR | TYPE_PTR;
            next_token();
            return n;
        }
        {
            long enum_value;

            if (replayed_enum_value(g_lex.tok_start_pos, &enum_value) ||
                ast_block_enum_value(g_lex.tok.text, &enum_value)) {
                bind_stat("A10.block_enum_value");
                if (g_s3p1_verify)
                    s3p1_use(g_lex.tok.text, g_lex.tok_start_pos, NULL, NULL,
                             ast_bind_building(ar), 1, 0);
                next_token();
                return ast_int_lit(ar, enum_value, TYPE_INT);
            }
        }
        n = ast_new(ar, AST_IDENT);
        n->sval = cur_text(ar);
        /* An object of an open block is named by its declaration. For any other
         * name, freeze the symbol selected while its lexical rename is still
         * active. A tree that is only probed has no declaration ids: there the
         * name takes the position of the block's pending declaration. */
        if (ast_bind_building(ar))
            n->decl_id = ast_bind_lookup_ident(n->sval);
        if (n->decl_id == 0)
            n->sym = find_sym(g_lex.tok.text);
        if (ast_bind_building(ar) && n->decl_id == 0) {
            int is_local = n->sym != NULL && n->sym->storage != SC_FUNC;
            const struct Sym *hidden =
                ast_bind_hidden_object(n->sval, is_local ? n->sym : NULL);

            if (hidden != NULL && ast_hidden_name_is_ambiguous(n->sval, hidden, !is_local))
                error_here("unsupported use of a block function that hides an object");
            if (hidden != NULL) {
                n->sym = find_global(n->sval);  /* `extern int f(int);` hides an object f */
                n->bound_global = n->sym != NULL;
            }
        }
        outer = n->sym;
        if (n->decl_id == 0 && !n->bound_global &&
            !(g_bind_overlay_on && n->sym != NULL && n->sym == ast_bind_overlay_find(n->sval))) {
            long pos = ast_block_decl_pos(n->sval);

            if (pos >= 0) {
                n->decl_pos = pos;
                n->sym = NULL;
            }
        }
        if (g_s3p1_pass == S3P1_GEN && n->sym != NULL)
            note_outer_use(n->sym, g_lex.tok_start_pos);
        ast_row_bind_ident(n, n->sym);
        if (ast_bind_building(ar) && !n->bound_global) {
            /* An enumerator of the block was a literal above, so one found
             * here belongs to a scope outside the declaration. */
            n->hides_enum = n->sym == NULL && find_enum_const(n->sval) >= 0 &&
                            (n->decl_id != 0 ||
                             ast_bind_declares_ident(n->sval, 0));
        }
        if (ar == &g_ast_arena || ar == &g_ast_init_arena) {
            n->rec = s3p1_ident_rec(n->sval, g_lex.tok_start_pos);
            s3p1_ident_use(n, ar);
        }
        if (n->sym == NULL)
            n->type = ast_pending_ident_type(n, ast_bind_building(ar));
        if (n->decl_id != 0)
            ast_row_bind_ident(n, ast_ident_symbol(n));
        if (g_s3p1_verify)
            s3p1_use(g_lex.tok.text, g_lex.tok_start_pos, n->sym, outer,
                     ast_bind_building(ar), 0, n->decl_id);
        next_token();
        return n;
    case '(':
        s_paren_run = g_lex.tok_start_pos == s_paren_pos ? s_paren_run + 1 : 1;
        next_token();
        s_paren_pos = g_lex.tok_start_pos;
        n = ast_build_expr(ar);          /* comma operator allowed in parens */
        if (n == NULL)
            return NULL;
        expect(')');
        return n;
    case ';': case ')': case ']': case '}': case ',': case ':': case TOK_EOF:
        /* No expression starts here, so an operand is missing (`x = ;`). */
        error_here("expected an expression");
        return NULL;
    default:
        return NULL;
    }
}

/* Operator chains are parsed in loops, but the passes after the parser walk
 * them recursively, about 2 KB of host stack per level. */
#define AST_EXPR_HEIGHT_MAX 2000

static int ast_expr_too_deep(const struct AstNode *n)
{
    if (n->height <= AST_EXPR_HEIGHT_MAX)
        return 0;
    error_here("expression nested too deeply (dcc allows chains of 2000 operators)");
    return 1;
}

/* Whether n designates a function, `f` or `*f`: a function is not an
 * object, so it cannot be assigned, incremented or decremented. dcc either
 * accepted `++*f` and `(*f)++` or reached MIR with `*f *= 2` and stopped
 * with "MIR emission is required" (syntax-crash-fuzz seed 3069018). */
static int ast_reject_function_target(const struct AstNode *n)
{
    while (n != NULL && n->kind == AST_UNARY && n->op == '*')
        n = n->a;
    if (n == NULL || n->kind != AST_IDENT || n->sym == NULL ||
        n->sym->storage != SC_FUNC)
        return 0;
    error_here("a function is not assignable");
    return 1;
}

/* Whether n is a conditional, or a struct member selected with `.` from a
 * conditional or a call. These are values, not objects, so they cannot be
 * assigned, incremented or decremented. Without this, dcc stored into the
 * temporary holding the value and reported success. */
static int ast_reject_value_target(const struct AstNode *n)
{
    const struct AstNode *base = n;

    while (base != NULL && base->kind == AST_MEMBER && base->op == '.')
        base = base->a;
    if (base == NULL || (base->kind != AST_COND && base->kind != AST_CALL) ||
        (base == n && base->kind == AST_CALL))
        return 0;
    error_here("expression is not assignable");
    return 1;
}

static int ast_reject_assignment_target(const struct AstNode *n)
{
    return ast_reject_function_target(n) || ast_reject_value_target(n);
}

/* Whether `&` is applied to an operand that cannot be an lvalue: a constant,
 * a call, or the result of an operator other than `*`, `[]`, `.` or `->`.
 * dcc reported `& &k` only as an unsupported expression, and under a cast
 * (`(char)& &k`, `(char)&(k + 1)`) reached MIR and stopped with "MIR
 * emission is required" (syntax-crash-fuzz seed 3161034). */
static int ast_reject_address_of_rvalue(const struct AstNode *n)
{
    switch (n->kind) {
    case AST_INT_LIT: case AST_FLOAT_LIT: case AST_CALL: case AST_POSTFIX:
    case AST_BINARY: case AST_LOGAND: case AST_LOGOR: case AST_ASSIGN:
    case AST_COND: case AST_CAST: case AST_COMMA: case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
        break;
    case AST_UNARY:
        if (n->op == '*')
            return 0;
        break;
    default:
        return 0;
    }
    error_here("cannot take address of an rvalue");
    return 1;
}

/* Whether `*&x` may be read as `x` for this object. A register object keeps
 * its `&x` so MIR lowering still diagnoses it; arrays, aggregates, functions
 * and function pointers keep their decay and call rules. */
static int ast_deref_address_is_identity(const struct Sym *symbol)
{
    if (symbol->is_vla)     /* `&v` has no type that knows the length */
        return 1;
    return !symbol->is_register && !symbol->is_array &&
           !symbol->is_funcptr && symbol->storage != SC_FUNC &&
           !type_is_struct_object(symbol->type);
}

/* Whether the form of the expression makes it an integer whatever the
 * pending declarations in its operands turn out to be: a literal, a sizeof,
 * a cast to an integer, or an operator that has no pointer or array result. */
static int ast_integer_by_form(const struct AstNode *n)
{
    switch (n->kind) {
    case AST_INT_LIT:
    case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
        return 1;
    case AST_IDENT: {
        struct Sym *symbol = ast_ident_symbol(n);

        if (symbol == NULL && n->type != 0)
            return type_ptr_depth(n->type) == 0 && !type_is_float(n->type) &&
                   !type_is_struct_object(n->type);
        if (ast_block_decl_hides(n->sval)) {
            bind_stat("A4.by_form_hidden");
            return 0;
        }
        return symbol != NULL && symbol->storage != SC_FUNC && !symbol->is_array &&
               !symbol->is_const_value && symbol->type != 0 &&
               type_ptr_depth(symbol->type) == 0 &&
               !type_is_struct_object(symbol->type) &&
               !type_is_float(symbol->type);
    }
    case AST_CAST:
        return type_ptr_depth(n->type) == 0 && !type_is_struct_object(n->type) &&
               n->type != 0;
    case AST_BINARY:
        return n->op == '&' || n->op == '|' || n->op == '^' || n->op == '*' ||
               n->op == '/' || n->op == '%' || n->op == TOK_SHL ||
               n->op == TOK_SHR;
    default:
        return 0;
    }
}

/* An lvalue subscript spelled with an integer literal before the pointer. */
static int ast_lvalue_subscript_reversible(const struct AstNode *index)
{
    return index->kind == AST_INDEX && index->a->kind == AST_INT_LIT;
}

/* Keep the compact read paths for the classic 1["x"] and 1[array]
 * spellings. Stores need the array or pointer in the base operand. */
static int ast_reverse_subscript(struct AstNode *index, int lvalue)
{
    struct AstNode *left = index->a;
    struct AstNode *right = index->b;
    struct Sym *symbol;
    int pointer_type;
    int no_deref;

    if (ast_pointer_expr_type(left, &pointer_type, &no_deref))
        return 0;
    if (!ast_pointer_expr_type(right, &pointer_type, &no_deref)) {
        /* A name of a pending nested block has no symbol, and a store through
         * it is only lowered with the pointer as the base. */
        if (right->kind == AST_MEMBER) {
            if (!ast_expr_is_array_decay(right) &&
                type_ptr_depth(ast_expr_type_for_sizeof(right)) == 0)
                return 0;
        } else if (right->kind != AST_IDENT) {
            return 0;
        } else if (right->type != 0) {
            if (type_ptr_depth(right->type) == 0)
                return 0;
        } else if (!(ast_block_decl_is_array(right->sval) ||
                     ((lvalue || ast_integer_by_form(left)) &&
                      ast_block_decl_hides(right->sval)))) {
            return 0;
        } else {
            bind_stat("A4.reverse_pending");
        }
    } else if (!lvalue && left->kind == AST_INT_LIT &&
               !type_is_struct_object(type_decay_ptr(pointer_type)) &&
               type_size(type_decay_ptr(pointer_type)) <= 2) {
        symbol = right->kind == AST_IDENT ? ast_ident_symbol(right) : NULL;
        if (right->kind == AST_STR_LIT || (symbol != NULL && symbol->is_array))
            return 0;
    }
    index->a = right;
    index->b = left;
    return 1;
}

static struct AstNode *ast_arithmetic(struct AstArena *ar, int k,
                                      struct AstNode *lhs, struct AstNode *rhs);

static struct AstNode *ast_row_index(struct AstArena *ar, struct AstNode *base,
                                     struct AstNode *index)
{
    struct AstNode *element = ast_new(ar, AST_INDEX);

    element->a = base;
    element->b = index != NULL ? index : ast_int_lit(ar, 0, TYPE_INT);
    ast_note_height(element);
    ast_row_bind_deref(element);
    return element;
}

/* Splits a sum of steps from an array of rows, a row or a pointer to one into
 * that base and the total step (NULL for none). NULL when p designates no row;
 * a one-dimensional named array keeps its spelling. A base `*q` is `q[0]`. */
static struct AstNode *ast_row_split(struct AstArena *ar, struct AstNode *p,
                                     struct AstNode **step)
{
    struct AstNode *base;
    struct AstNode *other;

    if (p->kind != AST_BINARY || (p->op != '+' && p->op != '-')) {
        if (p->row_ndims == 0 ||
            (p->row_object && p->row_ndims == 1 &&
             (p->kind == AST_IDENT || p->kind == AST_MEMBER)))
            return NULL;
        return p->kind == AST_UNARY && p->op == '*'
                   ? ast_row_index(ar, p->a, NULL) : p;
    }
    base = ast_row_split(ar, p->a, step);
    other = p->b;
    if (base == NULL && p->op == '+') {
        *step = NULL;
        base = ast_row_split(ar, p->b, step);
        other = p->a;
    }
    if (base == NULL || type_ptr_depth(ast_expr_value_type(other)) != 0)
        return NULL;
    if (*step == NULL && p->op == '+')
        *step = other;
    else
        *step = ast_arithmetic(ar, p->op, *step != NULL ? *step
                               : ast_int_lit(ar, 0, TYPE_INT), other);
    return base;
}

/* `*p` is `p[0]` and `(p + i)[j]` is `p[i + j]` (C11 6.5.2.1p2). Built that
 * way wherever rows are involved, every step takes the row its base
 * designates. index is NULL for `*p`. NULL when p designates no row, or for a
 * plain `*q` of a pointer to rows and a plain `q[j]`, which stay as they are. */
static struct AstNode *ast_row_subscript(struct AstArena *ar, struct AstNode *p,
                                         struct AstNode *index)
{
    struct AstNode *step = NULL;
    struct AstNode *base = ast_row_split(ar, p, &step);

    if (base == NULL ||
        (step == NULL && base == p && (index != NULL || !p->row_object)))
        return NULL;
    if (step != NULL && index != NULL)
        step = ast_arithmetic(ar, '+', step, index);
    return ast_row_index(ar, base, step != NULL ? step : index);
}

/* The parameter `T p[][n]` of whose rows n is one, or to which it points. */
static struct Sym *ast_runtime_param(const struct AstNode *n, int kind)
{
    struct Sym *symbol;

    if (n->kind != AST_IDENT)
        return n->runtime_row == kind ? &locals[n->runtime_param] : NULL;
    symbol = ast_ident_symbol(n);
    return kind == AST_RUNTIME_POINTER && symbol != NULL &&
           symbol->runtime_stride_name[0] != 0 ? symbol : NULL;
}

static struct AstNode *ast_mark_runtime(struct AstNode *n, const struct Sym *param, int kind)
{
    if (n->kind != AST_IDENT) {
        n->runtime_row = (unsigned char)(kind & 3);
        n->runtime_param = (int)(param - locals);
    }
    return n;
}

/* The length of a row is the value its parameter had at entry. No copy of that
 * is kept, so a function that changes the parameter may not step over rows. */
static void ast_check_row_length(const struct Sym *length)
{
    if (length->row_length_read && length->row_length_changed)
        error_here("a function that changes the length of a row may use it only in 'p[i][j]'");
}

/* n is assigned to, or its address is taken. */
static void ast_note_changed(const struct AstNode *n)
{
    struct Sym *symbol = n->kind == AST_IDENT ? ast_ident_symbol(n) : NULL;

    if (symbol == NULL || symbol->storage != SC_PARAM)
        return;
    symbol->row_length_changed = 1;
    ast_check_row_length(symbol);
}

static struct AstNode *ast_runtime_length(struct AstArena *ar, const struct Sym *param)
{
    struct AstNode *length = ast_new(ar, AST_IDENT);

    length->sval = ast_arena_strdup(ar, param->runtime_stride_name);
    length->sym = find_local(param->runtime_stride_name);
    length->type = TYPE_INT;
    if (length->sym != NULL) {
        length->type = length->sym->type;
        length->sym->row_length_read = 1;
        ast_check_row_length(length->sym);
    }
    return length;
}

/* count rows in elements. */
static struct AstNode *ast_runtime_elements(struct AstArena *ar, const struct Sym *param,
                                            struct AstNode *count)
{
    struct AstNode *length = ast_runtime_length(ar, param);

    return count == NULL || (count->kind == AST_INT_LIT && count->ival == 1)
               ? length : ast_arithmetic(ar, '*', count, length);
}

/* `p + count` or `p - count` for a pointer to rows. */
static struct AstNode *ast_runtime_step(struct AstArena *ar, int op, struct AstNode *p,
                                        struct AstNode *count)
{
    const struct Sym *param = ast_runtime_param(p, AST_RUNTIME_POINTER);

    if (count->kind == AST_INT_LIT && count->ival == 0)
        return p;
    return ast_mark_runtime(ast_arithmetic(ar, op, p, ast_runtime_elements(ar, param, count)),
                            param, AST_RUNTIME_POINTER);
}

/* n as a pointer to the elements of the rows. */
static struct AstNode *ast_runtime_cast(struct AstArena *ar, const struct Sym *param,
                                        struct AstNode *n)
{
    struct AstNode *cast = ast_cast(ar, param->type, n);

    cast->pointee_volatile_mask = param->pointee_volatile_mask |
        (unsigned int)(param->pointee_is_volatile != 0);
    return cast;
}

/* `*p` for a pointer to rows: the row is the address of its first element. */
static struct AstNode *ast_runtime_deref(struct AstArena *ar, struct AstNode *p)
{
    const struct Sym *param = ast_runtime_param(p, AST_RUNTIME_POINTER);

    return ast_mark_runtime(ast_runtime_cast(ar, param, p), param, AST_RUNTIME_ROW);
}

/* The pointer to a row: `&*p`, `&p[i]`. */
static struct AstNode *ast_runtime_address(struct AstArena *ar, struct AstNode *row)
{
    return row->kind == AST_INDEX ? ast_runtime_step(ar, '+', row->a, row->b) : row->a;
}

/* A row `p[i]` as a value of which the type is known; any other node as it is. */
static struct AstNode *ast_runtime_value(struct AstArena *ar, struct AstNode *n)
{
    return n->kind == AST_INDEX && n->runtime_row == AST_RUNTIME_ROW
               ? ast_runtime_deref(ar, ast_runtime_address(ar, n)) : n;
}

/* `p += count`, `p -= count`. */
static struct AstNode *ast_runtime_update(struct AstArena *ar, int op, struct AstNode *p,
                                          struct AstNode *count)
{
    const struct Sym *param = ast_runtime_param(p, AST_RUNTIME_POINTER);

    return ast_mark_runtime(ast_assign(ar, op, p, ast_runtime_elements(ar, param, count), 0),
                            param, AST_RUNTIME_POINTER);
}

/* A sum or a difference with a pointer to rows; NULL for any other. */
static struct AstNode *ast_runtime_sum(struct AstArena *ar, int op, struct AstNode *lhs,
                                       struct AstNode *rhs)
{
    const struct Sym *left = ast_runtime_param(lhs, AST_RUNTIME_POINTER);
    const struct Sym *right = ast_runtime_param(rhs, AST_RUNTIME_POINTER);
    const struct Sym *param = left != NULL ? left : right;

    if (param == NULL || (op != '+' && op != '-'))
        return NULL;
    if (type_ptr_depth(ast_expr_value_type(rhs)) == 0)
        return ast_runtime_step(ar, op, lhs, rhs);
    if (op == '+')
        return ast_runtime_step(ar, op, rhs, lhs);
    return ast_arithmetic(ar, '/',
                          ast_arithmetic(ar, '-', ast_runtime_cast(ar, param, lhs),
                                         ast_runtime_cast(ar, param, rhs)),
                          ast_cast(ar, TYPE_INT, ast_runtime_length(ar, param)));
}

/* The value of n is that of one of its operands. */
static void ast_runtime_bind_value(struct AstNode *n, const struct AstNode *operand)
{
    const struct Sym *param = ast_runtime_param(operand, AST_RUNTIME_POINTER);

    if (param != NULL)
        ast_mark_runtime(n, param, AST_RUNTIME_POINTER);
}

static struct AstNode *p_postfix_tail(struct AstArena *ar, struct AstNode *n)
{
    for (;;) {
        if (g_lex.tok.kind == '[') {
            struct AstNode *m = ast_new(ar, AST_INDEX);
            int base_type = ast_expr_type_for_sizeof(n);
            int invalid_base = 0;
            LexState subscript;
            if (n != NULL && n->kind == AST_IDENT) {
                struct Sym *base_sym = ast_ident_symbol(n);
                if (base_sym != NULL && !base_sym->is_array && type_ptr_depth(base_type) == 0)
                    invalid_base = 1;
            } else if (n != NULL && n->kind == AST_MEMBER && base_type != 0 &&
                       type_ptr_depth(base_type) == 0) {
                struct FieldDef *base_field = (n != NULL && n->kind == AST_MEMBER) ?
                    ast_member_field_for_sizeof(n) : NULL;
                if (base_field == NULL || !base_field->is_array)
                    invalid_base = 1;
            }
            if (invalid_base)
                subscript = lex_save();
            next_token();
            m->a = n;
            m->b = ast_build_expr(ar);
            if (m->b == NULL)
                return NULL;
            if (type_ptr_depth(base_type) == 0 && ast_reverse_subscript(m, 0))
                invalid_base = 0;
            if (invalid_base) {
                LexState end = lex_save();
                lex_restore(&subscript);
                error_here("subscripted value is not an array or pointer");
                lex_restore(&end);
            }
            expect(']');
            if (m->a->kind == AST_INT_LIT &&
                ast_row_stride(m->b) > type_size(m->b->row_type)) {
                struct AstNode *index = m->a; /* `1[a]` is the row a[1] */

                m->a = m->b;
                m->b = index;
            }
            if (ast_runtime_param(m->a, AST_RUNTIME_POINTER) != NULL) {
                if (m->a->kind == AST_IDENT && !(m->b->kind == AST_INT_LIT && m->b->ival == 0))
                    ast_mark_runtime(m, ast_ident_symbol(m->a), AST_RUNTIME_ROW);
                else {
                    n = ast_runtime_deref(ar, ast_runtime_step(ar, '+', m->a, m->b));
                    continue;
                }
            }
            n = ast_row_subscript(ar, m->a, m->b);
            if (n == NULL) {
                ast_note_height(m);
                ast_row_bind_deref(m);
                n = m;
            }
        } else if (g_lex.tok.kind == '(') {
            struct AstNode *call;

            /* `1.0f(1)` or `x(1)` for a plain int or struct x calls no
             * function; a struct value reached MIR and stopped with "MIR
             * emission is required" (syntax-crash-fuzz seed 3065224). */
            if (n->kind == AST_INT_LIT || n->kind == AST_FLOAT_LIT ||
                n->kind == AST_STR_LIT ||
                (n->kind == AST_IDENT && n->sym != NULL &&
                 n->sym->storage != SC_FUNC && !n->sym->is_array &&
                 type_ptr_depth(n->sym->type) == 0)) {
                error_here("called object is not a function");
                return NULL;
            }
            call = ast_call(ar, n, 0);
            next_token();
            if (g_lex.tok.kind != ')') {
                for (;;) {
                    struct AstNode *arg = p_assign(ar);
                    if (arg == NULL)
                        return NULL;
                    ast_list_push(ar, call, arg);
                    if (g_lex.tok.kind == ',') {
                        next_token();
                        continue;
                    }
                    break;
                }
            }
            expect(')');
            if (n->kind == AST_IDENT && n->sym != NULL && n->sym->has_proto) {
                /* A variadic call still needs every fixed argument: printf(). */
                if (call->list_len < n->sym->proto_nargs)
                    error_here("too few arguments to function call");
                else if (!n->sym->proto_variadic && call->list_len > n->sym->proto_nargs)
                    error_here("too many arguments to function call");
            }
            ast_row_bind_call(call);
            /* C89: calling an undeclared name declares a function returning int. */
            if (n->kind == AST_IDENT && n->sym == NULL && n->decl_id == 0 &&
                n->decl_pos == 0 && n->type == 0)
                call->type = TYPE_INT;
            n = call;
        } else if (g_lex.tok.kind == '.' || g_lex.tok.kind == TOK_ARROW) {
            struct AstNode *m = ast_new(ar, AST_MEMBER);
            m->op = g_lex.tok.kind;
            m->a = n = ast_runtime_value(ar, n);
            if (g_lex.tok.kind == '.')
                m->sym = ast_add_struct_return_member_temp(ar, n);
            next_token();
            if (g_lex.tok.kind != TOK_ID) {
                error_here("field name expected");
                return NULL;
            }
            m->sval = cur_text(ar);
            next_token();
            ast_note_height(m);
            ast_row_bind_field(m, ast_member_field_for_sizeof(m));
            n = m;
        } else if (g_lex.tok.kind == TOK_INC || g_lex.tok.kind == TOK_DEC) {
            struct AstNode *m;

            if (ast_reject_assignment_target(n))
                return NULL;
            if (ast_lvalue_subscript_reversible(n))
                ast_reverse_subscript(n, 1);
            ast_note_changed(n);
            if (ast_runtime_param(n, AST_RUNTIME_POINTER) != NULL) {
                const int increment = g_lex.tok.kind == TOK_INC;
                struct AstNode *one = ast_int_lit(ar, 1, TYPE_INT);

                n = ast_runtime_update(ar, increment ? TOK_ADDEQ : TOK_SUBEQ, n, one);
                n = ast_runtime_step(ar, increment ? '-' : '+', n, one);
                next_token();
                continue;
            }
            m = ast_new(ar, AST_POSTFIX);
            m->op = g_lex.tok.kind;
            m->a = n;
            next_token();
            ast_note_height(m);
            if (!n->row_object)
                ast_row_bind_value(m, n);
            n = m;
        } else {
            break;
        }
        if (ast_expr_too_deep(n))
            return NULL;
    }
    return n;
}

static struct AstNode *p_postfix(struct AstArena *ar)
{
    struct AstNode *n = p_primary(ar);
    if (n == NULL)
        return NULL;
    return p_postfix_tail(ar, n);
}

static struct AstNode *p_unary_operand(struct AstArena *ar);

/* Every nested operand (parentheses, unary chains, binary right operands)
 * passes through here; past this depth the expression is rejected rather
 * than overflowing the host stack. */
static struct AstNode *p_unary(struct AstArena *ar)
{
    static int depth;
    struct AstNode *n;

    if (depth >= 256) {
        error_here("expression nested too deeply");
        return NULL;
    }
    ++depth;
    n = p_unary_operand(ar);
    --depth;
    return n;
}

static struct AstNode *p_unary_operand(struct AstArena *ar)
{
    int k = g_lex.tok.kind;

    if (k == '-' || k == '+' || k == '!' || k == '~' ||
        k == '*' || k == '&' || k == TOK_INC || k == TOK_DEC) {
        struct AstNode *operand;
        struct AstNode *unary;
        next_token();
        operand = p_unary(ar);
        if (operand == NULL)
            return NULL;
        if ((k == TOK_INC || k == TOK_DEC) && ast_reject_assignment_target(operand))
            return NULL;
        /* `&1[a]` addresses the element like the stores it parallels. */
        if ((k == TOK_INC || k == TOK_DEC || k == '&') &&
            ast_lvalue_subscript_reversible(operand))
            ast_reverse_subscript(operand, 1);
        if (k == TOK_INC || k == TOK_DEC || k == '&')
            ast_note_changed(operand);
        if (k == '&' && operand->runtime_row == AST_RUNTIME_ROW)
            return ast_runtime_address(ar, operand);
        if (ast_runtime_param(operand, AST_RUNTIME_POINTER) != NULL) {
            if (k == '*')
                return ast_runtime_deref(ar, operand);
            if (k == TOK_INC || k == TOK_DEC)
                return ast_runtime_update(ar, k == TOK_INC ? TOK_ADDEQ : TOK_SUBEQ,
                                          operand, NULL);
        }
        operand = ast_runtime_value(ar, operand);
        if (k == '&' && ast_reject_address_of_rvalue(operand))
            return NULL;
        if (k == '*' && operand->kind == AST_UNARY && operand->op == '&' &&
            operand->a->kind == AST_COMPOUND_LITERAL &&
            (type_is_struct_object(operand->a->type) || (operand->a->sym != NULL && operand->a->sym->is_array)))
            return operand->a;
        if (k == '*' && operand->kind == AST_UNARY && operand->op == '&' &&
            operand->a->kind == AST_IDENT) {
            struct Sym *symbol = ast_ident_symbol(operand->a);
            /* Taking this address would exceed the type encoding's two
             * pointer levels. Cancel the pair before it loses a level. */
            if (symbol != NULL && !symbol->is_register &&
                type_ptr_depth(symbol->type) == 2)
                return operand->a;
            /* A nested-block local is not in the table yet, so its depth is
             * unknown; `*&x` is x whatever it is. */
            if (symbol == NULL && ast_ident_enum_index(operand->a) < 0)
                return operand->a;
            /* C11 6.5.3.2p3: neither operator is evaluated and the result is
             * x itself, so x's address is never taken. */
            if (symbol != NULL && ast_deref_address_is_identity(symbol)) {
                ++ast_deref_address_folds;
                return operand->a;
            }
        }
        if (k == '*') {
            struct AstNode *element = ast_row_subscript(ar, operand, NULL);

            if (element != NULL)
                return element;
        }
        unary = ast_unary(ar, k, operand, 0);
        unary->type = ast_expr_type_for_sizeof(unary);
        if (k == '*')
            ast_row_bind_deref(unary);
        else if (k == '&')
            ast_row_bind_address(unary);
        else if ((k == TOK_INC || k == TOK_DEC) && !operand->row_object)
            ast_row_bind_value(unary, operand);
        return unary;
    }

    if (k == TOK_SIZEOF) {
        next_token();
        if (g_lex.tok.kind == '(' && paren_starts_cast()) {
            struct AstNode *n = ast_new(ar, AST_SIZEOF_TYPE);
            int ty;
            int sz;
            int dims[MAX_ARRAY_DIMS];
            int dim_count;
            next_token();
            dim_count = parse_type_name_dimensions(&ty, &sz, dims);
            expect(')');
            if (g_lex.tok.kind == '{') {
                /* `sizeof (T){ ... }` is the size of a compound literal. */
                compound_literal_open_dimension(ty, &sz, dims, dim_count);
                n->kind = AST_SIZEOF_EXPR;
                n->a = p_postfix_tail(ar, ast_build_compound_literal(
                                              ar, ty, sz, dims, dim_count));
                n->type = ast_sizeof_result_type(n);
                return n;
            }
            n->ival = sz;
            n->type = ast_sizeof_result_type(n);
            return n;
        } else {
            struct AstNode *n = ast_new(ar, AST_SIZEOF_EXPR);
            n->a = p_unary(ar);
            if (n->a == NULL)
                return NULL;
            if (n->a->runtime_row == AST_RUNTIME_ROW) {
                const struct Sym *param = &locals[n->a->runtime_param];

                return ast_arithmetic(ar, '*', ast_runtime_length(ar, param),
                                      ast_int_lit(ar, type_size(type_decay_ptr(param->type)),
                                                  TYPE_INT | TYPE_UNSIGNED));
            }
            n->type = ast_sizeof_result_type(n);
            /* Resolve the operand's size during semantic processing, after
             * nested declaration spans have entered their symbols. */
            return n;
        }
    }

    if (k == '(' && paren_starts_cast()) {
        struct AstNode *operand;
        int cty;
        int csz;
        int dims[MAX_ARRAY_DIMS];
        int dim_count;
        unsigned int volatile_mask;
        struct AstNode *cast;
        struct Sym *prototype = NULL;
        LexState type_name;
        int ctype = 0;
        next_token();                    /* consume '(' */
        type_name = lex_save();
        dim_count = parse_type_name_dimensions(&cty, &csz, dims);
        volatile_mask = g_decl.pointee_volatile_mask |
            (unsigned int)(g_decl.pointee_is_volatile != 0);
        prototype = capture_funcptr_prototype(cty, g_funcptr_return_type != 0);
        if (type_ptr_depth(cty) > 0 && (g_typedef_array_dim_count > 0 || g_ptr_array_dim_count > 0 ||
                                        g_type_name_row || ct_is_kept(g_base_ctype) ||
                                        ct_kind(ct_target(g_base_ctype)) == CT_FUNCTION)) {
            LexState end = lex_save();

            lex_restore(&type_name);
            ctype = ct_type_name();
            lex_restore(&end);
        }
        expect(')');
        if (g_lex.tok.kind == '{') {
            compound_literal_open_dimension(cty, &csz, dims, dim_count);
            return p_postfix_tail(ar, ast_build_compound_literal(ar, cty,
                                                               csz, dims, dim_count));
        }
        operand = p_unary(ar);
        if (operand == NULL)
            return NULL;
        cast = ast_cast(ar, cty, operand);
        ast_row_bind_cast(cast, ctype);
        cast->pointee_volatile_mask = volatile_mask;
        cast->sym = prototype;
        return cast;
    }

    return p_postfix(ar);
}

/* Binary precedence: higher binds tighter; 0 means "not a binary operator". */
static int binop_level(int k)
{
    switch (k) {
    case '*': case '/': case '%':       return 10;
    case '+': case '-':                 return 9;
    case TOK_SHL: case TOK_SHR:         return 8;
    case '<': case '>':
    case TOK_LE: case TOK_GE:           return 7;
    case TOK_EQ: case TOK_NE:           return 6;
    case '&':                           return 5;
    case '^':                           return 4;
    case '|':                           return 3;
    case TOK_ANDAND:                    return 2;
    case TOK_OROR:                      return 1;
    default:                            return 0;
    }
}

/* Whether n's type is unknown at build: its value derives from a nested-block
 * local, directly, through an update, unary +, - or ~ or the right operand of
 * a comma, or through a binary whose own operand types were. */
int ast_types_deferred(const struct AstNode *n)
{
    while (n != NULL && n->kind == AST_COMMA)
        n = n->b;
    if (n == NULL)
        return 0;
    if (n->kind == AST_UNARY && (n->op == '-' || n->op == '~' || n->op == '+'))
        return ast_types_deferred(n->a);
    return n->deferred_types || ast_expr_base_ident_unresolved(n);
}

static int ast_binary_operand_is_bitfield(const struct AstNode *n)
{
    struct FieldDef *field;

    if (n == NULL || n->kind != AST_MEMBER)
        return 0;
    field = ast_member_field_for_sizeof(n);
    return field != NULL && field->bit_width > 0;
}

/* A typed arithmetic, shift, comparison or bitwise node. */
static struct AstNode *ast_arithmetic(struct AstArena *ar, int k,
                                      struct AstNode *lhs, struct AstNode *rhs)
{
    int left_type;
    int right_type;

    lhs = ast_binary(ar, AST_BINARY, k, lhs, rhs, 0);
    lhs->decl_id = ast_stepped_decl_id(lhs);
    lhs->type = ast_expr_type_for_sizeof(lhs);
    left_type = ast_promoted_operand_type(lhs->a);
    right_type = ast_promoted_operand_type(lhs->b);
    if (k == TOK_SHL || k == TOK_SHR)
        lhs->operand_type = left_type;
    else
        lhs->operand_type = common_arith_type(left_type, right_type);
    lhs->deferred_types = ast_types_deferred(lhs->a) ||
                          ast_types_deferred(lhs->b);
    if (lhs->deferred_types)
        bind_stat("A2.deferred_types_binary");
    ast_row_bind_arith(lhs);
    if (k != '<' && k != '>' && k != TOK_LE && k != TOK_GE &&
        k != TOK_EQ && k != TOK_NE &&
        (ast_binary_operand_is_bitfield(lhs->a) ||
         ast_binary_operand_is_bitfield(lhs->b)))
        lhs->type = lhs->operand_type;
    return lhs;
}

static struct AstNode *p_binary(struct AstArena *ar, int min_level)
{
    struct AstNode *lhs = p_unary(ar);
    if (lhs == NULL)
        return NULL;

    for (;;) {
        int k = g_lex.tok.kind;
        int lev = binop_level(k);
        struct AstNode *rhs;
        if (lev == 0 || lev < min_level)
            break;
        next_token();
        rhs = p_binary(ar, lev + 1);     /* left-associative */
        if (rhs == NULL)
            return NULL;
        if (k == TOK_ANDAND)
            lhs = ast_binary(ar, AST_LOGAND, k, lhs, rhs, 0);
        else if (k == TOK_OROR)
            lhs = ast_binary(ar, AST_LOGOR, k, lhs, rhs, 0);
        else {
            struct AstNode *sum;

            lhs = ast_runtime_value(ar, lhs);
            rhs = ast_runtime_value(ar, rhs);
            sum = ast_runtime_sum(ar, k, lhs, rhs);
            lhs = sum != NULL ? sum : ast_arithmetic(ar, k, lhs, rhs);
        }
        if (ast_expr_too_deep(lhs))
            return NULL;
    }
    return lhs;
}

/* An arm of a conditional: 1 for a null pointer constant, `(void *)0` too,
 * -1 for any other `void *`, else 0. */
static int ast_cond_void_arm(const struct AstNode *n)
{
    int is_void = (n->ctype != 0 ? ct_code(ct_value(n->ctype)) : ast_expr_type_for_sizeof(n)) ==
                  (TYPE_VOID | TYPE_PTR);

    if (n->kind == AST_CAST && is_void)
        n = n->a;
    return ast_null_pointer_const(n) ? 1 : -is_void;
}

static struct AstNode *p_conditional(struct AstArena *ar)
{
    static int depth;
    struct AstNode *c = p_binary(ar, 1);
    if (c != NULL && g_lex.tok.kind == '?') {
        struct AstNode *then_e;
        struct AstNode *else_e;
        next_token();
        then_e = ast_build_expr(ar);     /* full expression before ':' */
        if (then_e == NULL)
            return NULL;
        expect(':');
        if (depth >= AST_EXPR_HEIGHT_MAX) {
            error_here("expression nested too deeply (dcc allows chains of 2000 operators)");
            return NULL;
        }
        ++depth;
        else_e = p_conditional(ar);
        --depth;
        if (else_e == NULL)
            return NULL;
        {
            struct AstNode *conditional = ast_cond(ar, c, ast_runtime_value(ar, then_e),
                                                   ast_runtime_value(ar, else_e), 0);
            ast_runtime_bind_value(conditional, then_e);
            ast_runtime_bind_value(conditional, else_e);
            if (ast_expr_too_deep(conditional))
                return NULL;
            conditional->type = ast_expr_type_for_sizeof(conditional);
            conditional->deferred_types = ast_types_deferred(then_e) ||
                                          ast_types_deferred(else_e);
            if (conditional->deferred_types)
                bind_stat("A2.deferred_types_cond");
            /* The other arm of a null pointer constant names the row; any
             * other `void *` arm makes the result a `void *`. */
            if (ast_cond_void_arm(then_e) > 0)
                ast_row_bind_value(conditional, else_e);
            else if (ast_cond_void_arm(else_e) > 0 ||
                     (ast_cond_void_arm(then_e) == 0 && ast_cond_void_arm(else_e) == 0))
                ast_row_bind_value(conditional, ast_has_table_type(then_e) ? then_e : else_e);
            return conditional;
        }
    }
    return c;
}

static int is_assign_op(int k)
{
    return k == '=' ||
           k == TOK_ADDEQ || k == TOK_SUBEQ || k == TOK_MULEQ ||
           k == TOK_DIVEQ || k == TOK_MODEQ || k == TOK_ANDEQ ||
           k == TOK_OREQ  || k == TOK_XOREQ || k == TOK_SHLEQ ||
           k == TOK_SHREQ;
}

static struct AstNode *p_assign(struct AstArena *ar)
{
    static int depth;
    struct AstNode *lhs = p_conditional(ar);
    if (lhs != NULL && is_assign_op(g_lex.tok.kind)) {
        int op = g_lex.tok.kind;
        struct AstNode *rhs;
        next_token();
        if (depth >= AST_EXPR_HEIGHT_MAX) {
            error_here("expression nested too deeply (dcc allows chains of 2000 operators)");
            return NULL;
        }
        ++depth;
        rhs = p_assign(ar);              /* right-associative */
        --depth;
        if (rhs == NULL)
            return NULL;
        if (ast_reject_assignment_target(lhs))
            return NULL;
        if (ast_lvalue_subscript_reversible(lhs))
            ast_reverse_subscript(lhs, 1);
        if (op == '=' && type_ptr_depth(ast_expr_type_for_sizeof(lhs)) > 0 &&
            !ast_expr_is_pointer_assignment_rhs(rhs))
            error_here("incompatible integer to pointer assignment");
        ast_note_changed(lhs);
        if (op != '=' && ast_runtime_param(lhs, AST_RUNTIME_POINTER) != NULL)
            return ast_runtime_update(ar, op, lhs, rhs);
        lhs = ast_assign(ar, op, lhs, rhs, 0);
        ast_runtime_bind_value(lhs, lhs->a);
        if (!lhs->a->row_object)
            ast_row_copy(lhs, lhs->a);
        return ast_expr_too_deep(lhs) ? NULL : lhs;
    }
    return lhs;
}

struct AstNode *ast_build_expr(struct AstArena *ar)
{
    struct AstNode *n = p_assign(ar);
    while (n != NULL && g_lex.tok.kind == ',') {
        struct AstNode *rhs;
        next_token();
        rhs = p_assign(ar);
        if (rhs == NULL)
            return NULL;
        rhs = ast_runtime_value(ar, rhs);
        n = ast_binary(ar, AST_COMMA, ',', n, rhs, 0);
        ast_runtime_bind_value(n, rhs);
        ast_row_bind_value(n, rhs);
        if (ast_expr_too_deep(n))
            return NULL;
    }
    return n;
}

/* Build a single assignment-expression (no top-level comma operator).  Used for
 * declaration initializers, where a comma separates declarators rather than
 * acting as the comma operator. */
struct AstNode *ast_build_assign_expr(struct AstArena *ar)
{
    struct AstNode *n = p_assign(ar);
    return n;
}

/* Build a `return [expr] ;` statement node.  The caller guarantees the current
 * token is TOK_RETURN.  Consumes the keyword, an optional expression, and the
 * terminating ';'.  Returns NULL (declining, lexer left mid-statement for the
 * caller to restore) if the closing ';' is missing. */
static struct AstNode *ast_build_return_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *val = NULL;
    int ret_line = g_lex.tok_line;             /* the 'return' keyword's own line -
                                           * ast_new below would otherwise
                                           * stamp whatever token follows the
                                           * trailing ';', off by a line for
                                           * the common one-statement-per-line
                                           * case */

    next_token();                        /* consume 'return' */
    if (g_lex.tok.kind == ';' && ((current_return_type & 15) != TYPE_VOID ||
                                  type_ptr_depth(current_return_type) > 0 ||
                                  (current_return_type & TYPE_STRUCT))) {
        error_here("non-void function must return a value");
        return NULL;
    }
    if (g_lex.tok.kind != ';' && (val = ast_build_expr(ar)) == NULL)
        return NULL;
    if (g_lex.tok.kind != ';')
        return NULL;                     /* malformed: decline */
    next_token();                        /* consume ';' */

    n = ast_new(ar, AST_RETURN);
    n->line = ret_line;
    n->a = val;
    return n;
}

/* Build a bare `break ;` / `continue ;` jump.  The caller guarantees the
 * leading keyword.  Declines (NULL) if the ';' is missing. */
static struct AstNode *ast_build_jump_stmt(struct AstArena *ar, int kind)
{
    next_token();                        /* consume 'break' / 'continue' */
    if (g_lex.tok.kind != ';')
        return NULL;
    next_token();                        /* consume ';' */
    return ast_new(ar, kind);
}

/* Build `goto label ;`.  The caller guarantees the leading TOK_GOTO.  Stores
 * the label name in sval.  Declines (NULL) if the name or ';' is missing. */
static struct AstNode *ast_build_goto_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    char *name;

    next_token();                        /* consume 'goto' */
    if (g_lex.tok.kind != TOK_ID)
        return NULL;
    name = ast_arena_strdup(ar, g_lex.tok.text);
    next_token();                        /* consume label name */
    if (g_lex.tok.kind != ';')
        return NULL;
    next_token();                        /* consume ';' */

    n = ast_new(ar, AST_GOTO);
    n->sval = name;
    return n;
}

/* Build an ordinary expression statement `expr ;`.  The caller has positioned
 * the lexer at the start of the expression.  Declines (NULL) if the expression
 * is malformed or not terminated by ';' (the outer caller restores the lexer). */
static struct AstNode *ast_build_expr_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *e;

    e = ast_build_expr(ar);
    if (e == NULL || g_lex.tok.kind != ';')
        return NULL;
    next_token();                        /* consume ';' */

    n = ast_new(ar, AST_EXPR_STMT);
    n->a = e;
    return n;
}

/* Build a labeled statement `name : stmt`.  The caller has verified the current
 * token is TOK_ID.  Peeks for the ':' ; if absent this is an ordinary
 * expression statement, so we rewind and build that instead. */
static struct AstNode *ast_build_label_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *body;
    char *name;
    LexState _ls;

    _ls = lex_save();

    name = ast_arena_strdup(ar, g_lex.tok.text);
    next_token();                        /* consume the identifier */
    if (g_lex.tok.kind != ':') {
        /* Not a label: rewind to the identifier and build an expression
         * statement starting there. */
        lex_restore(&_ls);
        return ast_build_expr_stmt(ar);
    }
    next_token();                        /* consume ':' */

    body = ast_build_stmt(ar);
    if (body == NULL)
        return NULL;                     /* unsupported labeled statement */

    n = ast_new(ar, AST_LABEL);
    n->sval = name;
    n->b = body;
    return n;
}

/* Build `if ( cond ) then [else else] `.  The caller guarantees TOK_IF.
 * Declines (NULL) on malformed syntax or when a branch statement is itself
 * unsupported, leaving the lexer for the outer caller to restore. */
static struct AstNode *ast_build_if_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *cond;
    struct AstNode *then_s;
    struct AstNode *else_s = NULL;

    next_token();                        /* consume 'if' */
    if (g_lex.tok.kind != '(')
        return NULL;
    next_token();                        /* consume '(' */

    cond = ast_build_expr(ar);
    if (cond == NULL || g_lex.tok.kind != ')')
        return NULL;
    next_token();                        /* consume ')' */

    then_s = ast_build_stmt(ar);
    if (then_s == NULL)
        return NULL;

    if (g_lex.tok.kind == TOK_ELSE) {
        next_token();                    /* consume 'else' */
        else_s = ast_build_stmt(ar);
        if (else_s == NULL)
            return NULL;
    }

    n = ast_new(ar, AST_IF);
    n->a = cond;
    n->b = then_s;
    n->c = else_s;
    return n;
}

/* Build `while ( cond ) body`.  The caller guarantees TOK_WHILE.  Declines
 * (NULL) on malformed syntax or an unsupported body statement. */
static struct AstNode *ast_build_while_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *cond;
    struct AstNode *body;

    next_token();                        /* consume 'while' */
    if (g_lex.tok.kind != '(')
        return NULL;
    next_token();                        /* consume '(' */

    cond = ast_build_expr(ar);
    if (cond == NULL || g_lex.tok.kind != ')')
        return NULL;
    next_token();                        /* consume ')' */

    body = ast_build_stmt(ar);
    if (body == NULL)
        return NULL;

    n = ast_new(ar, AST_WHILE);
    n->a = cond;
    n->b = body;
    return n;
}

/* Build `do body while ( cond ) ;`.  The caller guarantees TOK_DO.  Declines
 * (NULL) on malformed syntax or an unsupported body statement. */
static struct AstNode *ast_build_do_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *cond;
    struct AstNode *body;

    next_token();                        /* consume 'do' */

    body = ast_build_stmt(ar);
    if (body == NULL)
        return NULL;

    if (g_lex.tok.kind != TOK_WHILE)
        return NULL;
    next_token();                        /* consume 'while' */
    if (g_lex.tok.kind != '(')
        return NULL;
    next_token();                        /* consume '(' */

    cond = ast_build_expr(ar);
    if (cond == NULL || g_lex.tok.kind != ')')
        return NULL;
    next_token();                        /* consume ')' */
    if (g_lex.tok.kind != ';')
        return NULL;
    next_token();                        /* consume ';' */

    n = ast_new(ar, AST_DOWHILE);
    n->a = cond;
    n->b = body;
    return n;
}

/* The case values of each switch being built, to diagnose a duplicate case
 * value or a second default label, which the switch lowering cannot
 * represent. Values are compared converted to the promoted controlling type. */
#define AST_SWITCH_NEST_MAX 64

struct AstSwitchCases {
    long *values;
    int count;
    int cap;
    int wide;               /* a 32-bit controlling expression */
    int has_default;
};

static struct AstSwitchCases ast_switch_cases[AST_SWITCH_NEST_MAX];
static int ast_switch_depth;

/* Report a label error once: a function body may be built more than once. */
static void ast_switch_label_error(long pos, int line, const char *msg)
{
    static long reported_pos[64];
    static int reported_line[64];
    static int nreported;
    int i;

    for (i = 0; i < nreported; ++i)
        if (reported_pos[i] == pos && reported_line[i] == line)
            return;
    if (asm_suppress_depth == 0 && nreported < 64) {
        reported_pos[nreported] = pos;
        reported_line[nreported++] = line;
    }
    dcc_error_at(g_lex.tok.file[0] ? g_lex.tok.file : (input_name ? input_name : "<input>"),
                 line, pos, msg, NULL);
}

static void ast_switch_note_case(long value, long pos, int line)
{
    struct AstSwitchCases *sw;
    int i;

    if (ast_switch_depth <= 0 || ast_switch_depth > AST_SWITCH_NEST_MAX)
        return;
    sw = &ast_switch_cases[ast_switch_depth - 1];
    value = sw->wide ? (long)(value & 0xffffffffL) : (long)(value & 0xffffL);
    for (i = 0; i < sw->count; ++i) {
        if (sw->values[i] == value) {
            char msg[64];
            sprintf(msg, "duplicate case value %ld", value);
            ast_switch_label_error(pos, line, msg);
            return;
        }
    }
    if (sw->count == sw->cap) {
        int cap = sw->cap ? sw->cap * 2 : 16;
        long *values = (long *)realloc(sw->values, (size_t)cap * sizeof(long));
        if (values == NULL)
            fatal("out of memory");
        sw->values = values;
        sw->cap = cap;
    }
    sw->values[sw->count++] = value;
}

static struct AstNode *ast_build_case_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    long cv;
    long pos = g_lex.tok_start_pos;
    int line = g_lex.tok_line;

    next_token();                        /* consume 'case' */
    cv = parse_typed_const_long_expr();
    if (g_lex.tok.kind != ':')
        return NULL;
    next_token();                        /* consume ':' */
    ast_switch_note_case(cv, pos, line);

    n = ast_new(ar, AST_CASE);
    n->ival = cv;
    n->b = ast_build_stmt(ar);
    if (n->b == NULL)
        return NULL;
    return n;
}

static struct AstNode *ast_build_default_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    long pos = g_lex.tok_start_pos;
    int line = g_lex.tok_line;

    next_token();                        /* consume 'default' */
    if (g_lex.tok.kind != ':')
        return NULL;
    next_token();                        /* consume ':' */
    if (ast_switch_depth > 0 && ast_switch_depth <= AST_SWITCH_NEST_MAX) {
        struct AstSwitchCases *sw = &ast_switch_cases[ast_switch_depth - 1];
        if (sw->has_default)
            ast_switch_label_error(pos, line, "multiple default labels in one switch");
        sw->has_default = 1;
    }

    n = ast_new(ar, AST_DEFAULT);
    n->b = ast_build_stmt(ar);
    if (n->b == NULL)
        return NULL;
    return n;
}

/* Build a narrow structural `for` slice: for ([init] ; [cond] ; [inc]) body.
 * A C99 for-init declaration is captured as an AST_DECL span; an expression
 * init is gated separately.  Increment is gated like a dead-result expression
 * statement so snippet fast-path shapes still defer. */
static struct AstNode *ast_build_decl_span(struct AstArena *ar);

static int ast_block_decl_count;
static void ast_block_decl_push(const struct AstNode *decl);
static void ast_decl_span_bind_tags(struct AstArena *ar, const struct AstNode *n);
static void ast_decl_span_note_enum_uses(struct AstArena *ar, const struct AstNode *n);
static void ast_decl_span_bind_names(const struct AstNode *n, int functions);
static void ast_decl_span_bind(struct AstArena *ar, const struct AstNode *n, int scope_mark,
                               int for_init);

static struct AstNode *ast_build_for_stmt_scoped(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *init = NULL;
    struct AstNode *cond = NULL;
    struct AstNode *inc = NULL;
    struct AstNode *body;

    next_token();                        /* consume 'for' */
    if (g_lex.tok.kind != '(')
        return NULL;
    next_token();                        /* consume '(' */

    if (starts_type()) {
        /* C99 for-init declaration `for (int i = 0; ...)`: capture it as an
         * AST_DECL span (consumes through the first ';') for direct metadata
         * replay and for-scope rename handling. */
        init = ast_build_decl_span(ar);
        if (init == NULL)
            return NULL;
        ast_block_decl_push(init);
        ast_decl_span_bind_tags(ar, init);
        ast_decl_span_note_enum_uses(ar, init);
        ast_decl_span_bind_names(init, 0);
        ast_decl_span_bind(ar, init, ast_bind_scope_mark(), 1);
    } else {
        if (g_lex.tok.kind != ';' && (init = ast_build_expr(ar)) == NULL)
            return NULL;
        if (g_lex.tok.kind != ';')
            return NULL;
        next_token();                    /* consume first ';' */
    }

    if (g_lex.tok.kind != ';' && (cond = ast_build_expr(ar)) == NULL)
        return NULL;
    if (g_lex.tok.kind != ';')
        return NULL;
    next_token();                        /* consume second ';' */

    if (g_lex.tok.kind != ')' && (inc = ast_build_expr(ar)) == NULL)
        return NULL;
    if (g_lex.tok.kind != ')')
        return NULL;
    next_token();                        /* consume ')' */

    body = ast_build_stmt(ar);
    if (body == NULL)
        return NULL;

    n = ast_new(ar, AST_FOR);
    n->a = init;
    n->b = cond;
    n->c = inc;
    n->d = body;

    /* The cyclic-byte-fill metadata plan needs a one-byte
     * frame slot for its rolling counter. Local frame layout is finalised
     * during this build pass (add_local_alloc grows the running frame size
     * as declarations/temporaries are encountered), before codegen emits the
     * function prologue - so the slot must be reserved here, not later at
     * codegen time. Stash the resulting Sym* on the node (AST_FOR does not
     * otherwise use n->sym) for the metadata planner to pick up. */
    if (ast_for_mod_fill_supported(n, NULL, NULL, NULL, NULL, NULL))
        n->sym = add_local_alloc("#modfill", TYPE_CHAR | TYPE_UNSIGNED, 1);

    return n;
}

/* A for-init declaration scopes its tags and enumerators to the statement,
 * so they are bound while the statement is built and dropped after it. */
static struct AstNode *ast_build_for_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    int enum_base = nenum_consts;
    int enum_scope = enum_scope_base;
    int enum_floor = ast_block_enum_floor;
    int bind_mark = ast_bind_scope_mark();
    int decl_base = ast_block_decl_count;
    long open_pos = g_lex.tok_start_pos;

    /* Enumerators the init declares fold to their values as the statement is
     * built, as a block's do, even when the for is not inside a built block. */
    if (ast_block_enum_floor < 0)
        ast_block_enum_floor = nenum_consts;
    enum_scope_base = nenum_consts;
    enter_tag_scope();
    n = ast_build_for_stmt_scoped(ar);
    if (n != NULL)
        s3p1_span(open_pos, g_lex.tok_start_pos);
    leave_tag_scope();
    ast_bind_scope_release(bind_mark);
    ast_block_decl_count = decl_base;
    nenum_consts = enum_base;
    enum_scope_base = enum_scope;
    ast_block_enum_floor = enum_floor;
    return n;
}

/* Build `switch (expr) statement`.  The statement may be a brace block or any
 * single statement; case/default labels may be nested inside the body, as C
 * permits.  Switch codegen scans the body recursively for labels. */
static struct AstNode *ast_build_switch_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    struct AstNode *ctrl;
    struct AstNode *body;

    next_token();                        /* consume 'switch' */
    if (g_lex.tok.kind != '(')
        return NULL;
    next_token();                        /* consume '(' */

    ctrl = ast_build_expr(ar);
    if (ctrl == NULL || g_lex.tok.kind != ')')
        return NULL;
    next_token();                        /* consume ')' */

    if (ast_switch_depth < AST_SWITCH_NEST_MAX) {
        struct AstSwitchCases *sw = &ast_switch_cases[ast_switch_depth];
        sw->count = 0;
        sw->has_default = 0;
        sw->wide = type_size(ast_promoted_operand_type(ctrl)) == 4;
    }
    ++ast_switch_depth;
    body = ast_build_stmt(ar);
    --ast_switch_depth;
    if (body == NULL)
        return NULL;

    n = ast_new(ar, AST_SWITCH);
    n->a = ctrl;
    n->b = body;
    return n;
}

/* A captured local-declaration token span.  The AST records where a local
 * declaration begins so the emitter can re-seek the lexer and replay the
 * declaration parser/codegen (rebuilding locals[] / frame offsets exactly as
 * the frame-sizing scan did), instead of duplicating declaration lowering in
 * the AST walker. */
#define DECL_SPAN_MAX_NAMES 12
#define DECL_SPAN_NAME_LEN 32

struct DeclBinding {
    const char *name;
    struct DeclBinding *next;
    long pos;           /* source position of the declarator's name */
    int is_array;
    int value_type;     /* type of a use as a value (an array decays), 0 if unknown */
};

struct DeclSpan {
    long posi;
    long tok_start_pos;
    int line_no;
    int tok_line;
    int unsupported_for_storage;
    /* The declaration defines a struct, union or enum tag with a body. */
    int defines_tag;
    /* A static assertion, a typedef or tags alone: hides no object. An
     * enumerator is found before the object of its name (ast_block_enum_value). */
    int no_object;
    struct Token tok;
    /* Name facts recorded while scanning, for range proofs that must know
     * whether a nested declaration can write or shadow a loop counter without
     * replaying it. Overflow flags make the predicates answer "yes". */
    const char *touched[DECL_SPAN_MAX_NAMES];
    const char *declared[DECL_SPAN_MAX_NAMES];
    int touched_count;
    int declared_count;
    int names_overflow;
    /* Declarators alone, without the conservative matches used in proofs. */
    struct DeclBinding *bindings;
    /* `[register] int NAME = <decimal literal>;` exactly: counter_name is
     * NAME and counter_init its value; otherwise counter_name[0] == 0. */
    char counter_name[DECL_SPAN_NAME_LEN];
    long counter_init;
    /* The declarators bound at build time and how the bind ended (0 not
     * attempted, 1 bound, 2 gave up). */
    struct AstBoundDecl *bound;
    int bind_state;
    /* The names that are an enumerator hiding an object, in source order. The
     * replay parses the initializers again without the scopes to tell. */
    struct DeclEnumUse *enum_uses;
};

struct DeclEnumUse {
    struct DeclEnumUse *next;
    long pos;
    long value;
};

/* The span being replayed and the last of its enum_uses that was asked for. */
static const struct DeclSpan *s_replay_span;
static const struct DeclEnumUse *s_replay_enum;

static int replayed_enum_value(long pos, long *value)
{
    const struct DeclEnumUse *use = s_replay_enum;

    if (s_replay_span == NULL)
        return 0;
    if (use == NULL || use->pos > pos)
        use = s_replay_span->enum_uses;
    while (use != NULL && use->pos < pos)
        use = use->next;
    if (use == NULL || use->pos != pos)
        return 0;
    s_replay_enum = use;
    *value = use->value;
    return 1;
}

static void decl_span_add_name(struct AstArena *ar, const char **names, int *count,
                               int *overflow, const char *text)
{
    int i;

    for (i = 0; i < *count; ++i)
        if (strcmp(names[i], text) == 0)
            return;
    if (*count >= DECL_SPAN_MAX_NAMES) {
        *overflow = 1;
        return;
    }
    names[(*count)++] = ast_arena_strdup(ar, text);
}

static int decl_span_has_name(const char *const *names, int count,
                              const char *name)
{
    int i;

    for (i = 0; i < count; ++i)
        if (strcmp(names[i], name) == 0)
            return 1;
    return 0;
}

static int tok_is_compound_assign(int kind)
{
    return kind >= TOK_ADDEQ && kind <= TOK_SHREQ;
}

/* Capture the declaration that begins at the current lexer position as an
 * AST_DECL span node and advance past it so sibling parsing can continue.  A
 * declaration ends at the first ';' seen at bracket depth zero; ( [ {
 * (initializers, struct/union bodies, function-pointer parens) nest and are
 * skipped wholesale.  String/char literals are single tokens, so an embedded
 * ';' never trips the scan.  Returns NULL on a truncated declaration. */
static struct AstNode *ast_build_decl_span(struct AstArena *ar)
{
    struct AstNode *n;
    struct DeclSpan *sp;
    int depth;
    int prev_kind;
    int counter_step;
    int is_typedef;
    int in_initializer = 0;
    int parenthesized_declarator = 0;
    int recorded_declarator = 0;
    int previous_was_tag = 0;
    int tag_state = 0;
    int previous_was_open_paren = 0;
    int tag_has_members = 0;
    int in_members = 0;
    int identifier_candidate = 0;
    char identifier[sizeof(g_lex.tok.text)];
    long identifier_pos = 0;
    char prev_id[MAX_TOK_TEXT];

    sp = (struct DeclSpan *)ast_arena_alloc(ar, sizeof(struct DeclSpan));
    sp->posi = g_lex.posi;
    sp->tok_start_pos = g_lex.tok_start_pos;
    sp->line_no = g_lex.line_no;
    sp->tok_line = g_lex.tok_line;
    sp->unsupported_for_storage = 0;
    sp->defines_tag = 0;
    sp->no_object = 0;
    sp->tok = g_lex.tok;
    sp->touched_count = 0;
    sp->declared_count = 0;
    sp->names_overflow = 0;
    sp->bindings = NULL;
    sp->counter_name[0] = 0;
    sp->counter_init = 0;
    sp->bound = NULL;
    sp->bind_state = 0;
    sp->enum_uses = NULL;
    prev_kind = 0;
    prev_id[0] = 0;
    counter_step = 0;
    is_typedef = g_lex.tok.kind == TOK_TYPEDEF || g_lex.tok.kind == TOK_STATIC_ASSERT;

    depth = 0;
    for (;;) {
        int kind = g_lex.tok.kind;
        if (kind == TOK_EOF)
            return NULL;
        /* An object declarator names one binding before its initializer or
         * dimensions. A parenthesized pointer declarator puts that name
         * immediately inside `(*...)`. Tags and initializer uses are separate. */
        if (!is_typedef && !in_initializer && !recorded_declarator &&
            identifier_candidate &&
            ((depth == 0 && (kind == '=' || kind == ';' || kind == ',' || kind == '[')) ||
             (depth == 1 && parenthesized_declarator && (kind == ')' || kind == '[')))) {
            struct DeclBinding *binding = ast_arena_alloc(ar, sizeof(*binding));

            binding->name = ast_arena_strdup(ar, identifier);
            binding->pos = identifier_pos;
            binding->is_array = depth == 0 && kind == '[';
            binding->value_type = 0;
            note_typedef_hider(identifier);
            binding->next = sp->bindings;
            sp->bindings = binding;
            recorded_declarator = 1;
        }
        if (depth == 0 && kind == '=')
            in_initializer = 1;
        if (depth == 0 && kind == ',') {
            in_initializer = 0;
            recorded_declarator = 0;
        }
        if (depth == 0 && kind == '(') {
            previous_was_open_paren = !in_initializer && !recorded_declarator;
            parenthesized_declarator = 0;
        } else if (depth == 1 && previous_was_open_paren) {
            parenthesized_declarator = kind == '*';
            previous_was_open_paren = 0;
        }
        identifier_candidate = !is_typedef && !in_initializer && !recorded_declarator &&
            kind == TOK_ID && !previous_was_tag &&
            prev_kind != 0 &&   /* the first token is a specifier, even in `T;` */
            (depth == 0 || (depth == 1 && parenthesized_declarator));
        if (identifier_candidate) {
            strcpy(identifier, g_lex.tok.text);
            identifier_pos = g_lex.tok_start_pos;
        }
        previous_was_tag = kind == TOK_STRUCT || kind == TOK_UNION || kind == TOK_ENUM;
        if (previous_was_tag) {
            tag_state = 1;
            tag_has_members = kind != TOK_ENUM;
        }
        else if (tag_state == 1 && kind == TOK_ID)
            tag_state = 2;
        else {
            if (tag_state != 0 && kind == '{') {
                sp->defines_tag = 1;
                if (depth == 0)
                    in_members = tag_has_members;
            } else if (depth == 0)
                in_members = 0;
            tag_state = 0;
        }
        /* Name facts: an identifier is touched when it is written or has its
         * address taken anywhere in the span, and declared when it sits in
         * declarator position (followed by = ; , [ ) near depth zero), which a
         * struct or union member is not. */
        if (prev_kind == TOK_ID) {
            if (kind == TOK_INC || kind == TOK_DEC || kind == '=' ||
                tok_is_compound_assign(kind))
                decl_span_add_name(ar, sp->touched, &sp->touched_count,
                                   &sp->names_overflow, prev_id);
            if (depth <= 1 && !in_members && (kind == '=' || kind == ';' || kind == ',' ||
                               kind == '[' || kind == ')'))
                decl_span_add_name(ar, sp->declared, &sp->declared_count,
                                   &sp->names_overflow, prev_id);
        }
        if (kind == TOK_ID) {
            if (prev_kind == TOK_INC || prev_kind == TOK_DEC || prev_kind == '&')
                decl_span_add_name(ar, sp->touched, &sp->touched_count,
                                   &sp->names_overflow, g_lex.tok.text);
            strcpy(prev_id, g_lex.tok.text);
        } else if (prev_kind == '&' && kind == '(')
            sp->names_overflow = 1;
        /* Counter shape `[register] int NAME = <decimal literal> ;`. */
        switch (counter_step) {
        case 0:
            counter_step = kind == TOK_REGISTER ? 0 : kind == TOK_INT ? 1 : -1;
            break;
        case 1:
            if (kind == TOK_ID && strlen(g_lex.tok.text) < DECL_SPAN_NAME_LEN) {
                strcpy(sp->counter_name, g_lex.tok.text);
                counter_step = 2;
            } else
                counter_step = -1;
            break;
        case 2:
            counter_step = kind == '=' ? 3 : -1;
            break;
        case 3:
            if (kind == TOK_NUM && !g_tok_long_suffix && !g_tok_unsigned_suffix &&
                g_lex.tok.val >= 0 && g_lex.tok.val <= 0x7fff) {
                sp->counter_init = g_lex.tok.val;
                counter_step = 4;
            } else
                counter_step = -1;
            break;
        case 4:
            counter_step = kind == ';' && depth == 0 ? 5 : -1;
            break;
        default:
            break;
        }
        if (counter_step < 0)
            sp->counter_name[0] = 0;
        prev_kind = kind;
        /* C99/C11 6.8.5p3 permits only object declarations with storage class
         * auto or register in a for-init declaration.  dcc treats auto/register
         * as automatic locals; `register` remains an allocation hint, exactly
         * as in block scope.  The
         * remaining explicit storage classes and function specifiers
         * (static/extern/typedef/inline) are rejected here; direct function
         * declarations are caught separately during replay. A declaration that
         * only defines a tag or enum is accepted (see ast_stmt_supported). */
        if (depth == 0 &&
            (g_lex.tok.kind == TOK_EXTERN || g_lex.tok.kind == TOK_STATIC ||
             g_lex.tok.kind == TOK_TYPEDEF || g_lex.tok.kind == TOK_INLINE ||
             g_lex.tok.kind == TOK_NORETURN))
            sp->unsupported_for_storage = 1;
        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{') {
            depth++;
        } else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}') {
            if (depth > 0)
                depth--;
        } else if (g_lex.tok.kind == ';' && depth == 0) {
            next_token();                /* consume the terminating ';' */
            break;
        }
        next_token();
    }

    n = ast_new(ar, AST_DECL);
    n->aux = sp;
    n->line = sp->tok_line;
    return n;
}

int ast_decl_span_touches_name(const struct AstNode *n, const char *name)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL || (sp = n->aux) == NULL)
        return 1;
    if (sp->names_overflow) {
        bind_stat("A9.names_overflow_touch");
        return 1;
    }
    return decl_span_has_name(sp->touched, sp->touched_count, name) ||
           decl_span_has_name(sp->declared, sp->declared_count, name);
}

int ast_decl_span_declares_name(const struct AstNode *n, const char *name)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL || (sp = n->aux) == NULL)
        return 1;
    if (sp->names_overflow) {
        bind_stat("A9.names_overflow_declare");
        return 1;
    }
    return decl_span_has_name(sp->declared, sp->declared_count, name);
}

const struct AstBoundDecl *ast_decl_bound_records(const struct AstNode *n)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL || (sp = n->aux) == NULL ||
        sp->bind_state != 1)
        return NULL;
    return sp->bound;
}

int ast_decl_unbound_may_declare(const struct AstNode *n, const char *name)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL || (sp = n->aux) == NULL ||
        sp->bind_state != 2 || sp->no_object)
        return 0;
    if (sp->names_overflow) {
        bind_stat("A9.names_overflow_may_declare");
        return 1;
    }
    return decl_span_has_name(sp->declared, sp->declared_count, name);
}

const char *ast_decl_span_int_counter(const struct AstNode *n, long *init)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL || (sp = n->aux) == NULL ||
        sp->counter_name[0] == 0 || sp->counter_init > 0x7fff)
        return NULL;
    bind_stat("A8.counter_hit");
    *init = sp->counter_init;
    return sp->counter_name;
}

int ast_for_decl_storage_supported(const struct AstNode *n)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL)
        return 0;
    sp = (const struct DeclSpan *)n->aux;
    return sp != NULL && !sp->unsupported_for_storage;
}

/* Whether a for-init declares a function, or nothing at all: it must declare
 * an object or a tag. A span without records is judged when it is replayed. */
int ast_for_decl_declares_function(const struct AstNode *n)
{
    const struct AstBoundDecl *rec;

    for (rec = ((const struct DeclSpan *)n->aux)->bound; rec != NULL; rec = rec->next)
        if (!rec->is_object)
            return 1;
    return 0;
}

int ast_for_decl_is_empty(const struct AstNode *n)
{
    const struct DeclSpan *sp = (const struct DeclSpan *)n->aux;

    return sp->bind_state == 1 && sp->bound == NULL && !sp->defines_tag;
}

/* Seeks the lexer to the start of the declaration span n captures, saving
 * the caller's own lexer position into *save for a later
 * ast_decl_span_restore. Returns 0 (no seek performed, *save untouched) if
 * n isn't a usable AST_DECL span - not a declaration at all, or one
 * ast_build_decl_span already marked unsupported_for_storage. Exposed for
 * dcc_func.c's try_scan_inline_local_decl, which needs to speculatively
 * re-parse just a declaration's declarator + initializer as a real
 * expression AST (via ast_build_expr) - unlike ast_emit_decl_span just
 * above, it never emits anything, so it can't share that function's
 * emitting declaration codegen path. struct DeclSpan itself stays private
 * to this file; only this seek/restore pair crosses the module boundary. */
static int ast_decl_span_seek_any(const struct AstNode *n, struct DeclSpanSave *save)
{
    const struct DeclSpan *sp;

    if (n == NULL || n->kind != AST_DECL)
        return 0;
    sp = (const struct DeclSpan *)n->aux;
    if (sp == NULL)
        return 0;

    save->posi = g_lex.posi;
    save->tok_start_pos = g_lex.tok_start_pos;
    save->line_no = g_lex.line_no;
    save->tok_line = g_lex.tok_line;
    save->tok = g_lex.tok;

    g_lex.posi = sp->posi;
    g_lex.tok_start_pos = sp->tok_start_pos;
    g_lex.line_no = sp->line_no;
    g_lex.tok_line = sp->tok_line;
    g_lex.tok = sp->tok;
    return 1;
}

int ast_decl_span_seek(const struct AstNode *n, struct DeclSpanSave *save)
{
    const struct DeclSpan *sp = n != NULL && n->kind == AST_DECL
        ? (const struct DeclSpan *)n->aux : NULL;

    if (sp == NULL || sp->unsupported_for_storage)
        return 0;
    return ast_decl_span_seek_any(n, save);
}

void ast_decl_span_restore(const struct DeclSpanSave *save)
{
    g_lex.posi = save->posi;
    g_lex.tok_start_pos = save->tok_start_pos;
    g_lex.line_no = save->line_no;
    g_lex.tok_line = save->tok_line;
    g_lex.tok = save->tok;
}

/* Whether the text of declaration n names `name`. */
int ast_decl_span_names(const struct AstNode *n, const char *name)
{
    struct DeclSpanSave save;
    int depth = 0;
    int found = 0;

    if (!ast_decl_span_seek_any(n, &save))
        return 1;
    while (!found && g_lex.tok.kind != TOK_EOF && (depth > 0 || g_lex.tok.kind != ';')) {
        depth += (g_lex.tok.kind == '{') - (g_lex.tok.kind == '}');
        found = g_lex.tok.kind == TOK_ID && !strcmp(g_lex.tok.text, name);
        next_token();
    }
    ast_decl_span_restore(&save);
    return found;
}

/* Whether the initializer of a compound literal, which is read again when it is
 * lowered, names `name`. */
int ast_compound_literal_names(const struct AstNode *n, const char *name)
{
    const struct AstCompoundLitSpan *sp = (const struct AstCompoundLitSpan *)n->aux;
    LexState lex = lex_save();
    int depth = 0;
    int found = 0;

    g_lex.posi = sp->posi;
    g_lex.tok_start_pos = sp->tok_start_pos;
    g_lex.line_no = sp->line_no;
    g_lex.tok_line = sp->tok_line;
    g_lex.tok = sp->tok;
    do {
        depth += (g_lex.tok.kind == '{') - (g_lex.tok.kind == '}');
        found = g_lex.tok.kind == TOK_ID && !strcmp(g_lex.tok.text, name);
        next_token();
    } while (!found && depth > 0 && g_lex.tok.kind != TOK_EOF);
    lex_restore(&lex);
    return found;
}

/* Can the declaration n, whose initializers are not built yet, write to name
 * or let its address out, or does it give name a first value over a byte? An element read is what an array may be named for;
 * with any operator that writes or takes an address, assume the worst. */
int ast_decl_span_may_write(const struct AstNode *n, const char *name, int is_array)
{
    struct DeclSpanSave save;
    int depth = 0;
    int named = 0;
    int writes = 0;
    int bare = 0;
    int assigned = 0;
    const struct AstBoundDecl *rec;

    if (!ast_decl_span_seek_any(n, &save))
        return n != NULL && n->kind == AST_DECL;
    for (rec = ((const struct DeclSpan *)n->aux)->bound; rec != NULL; rec = rec->next)
        if (!strcmp(rec->r.source_name, name) &&
            !narrow_dep_is_unsigned_byte(&rec->view, is_array) &&
            (rec->r.is_extern || rec->view.init_over_byte ||
             (rec->view.is_const_value && rec->view.const_value > 255)))
            writes = named = 1;
    while (g_lex.tok.kind != TOK_EOF && (depth > 0 || g_lex.tok.kind != ';')) {
        int k = g_lex.tok.kind;
        int is_name = k == TOK_ID && !strcmp(g_lex.tok.text, name);

        if (k == '(' || k == '[' || k == '{')
            ++depth;
        else if (k == ')' || k == ']' || k == '}')
            --depth;
        else if (k == '&' || k == TOK_INC || k == TOK_DEC || k == TOK_SIZEOF ||
                 (k == '=' && (depth > 0 || assigned)) || (k >= TOK_ADDEQ && k <= TOK_SHREQ))
            writes = 1;
        if (depth == 0 && (k == '=' || k == ','))
            assigned = k == '=';
        next_token();
        if (is_name) {
            named = 1;
            bare |= is_array && g_lex.tok.kind != '[';
        }
    }
    ast_decl_span_restore(&save);
    return named && (writes || bare);
}

/* Re-emit a captured local-declaration span (see ast_build_decl_span).  The
 * lexer is transiently re-seeked to the declaration, declaration codegen runs
 * (mirroring gen_compound's declaration branch exactly, so locals[] / frame
 * offsets match the frame-sizing scan), then the
 * lexer is restored - leaving no net cursor movement for the surrounding AST
 * walk. */
void ast_replay_decl_span(const struct AstNode *n)
{
    struct DeclSpan *sp = (struct DeclSpan *)n->aux;
    LexState _ls = lex_save();
    struct AstBindCursor cursor;
    const struct DeclSpan *outer_span = s_replay_span;

    if (!scan_mode)
        ast_bind_replay_enter(&cursor, sp->bound, sp->bind_state, sp->tok_line);
    g_lex.posi = sp->posi;
    g_lex.tok_start_pos = sp->tok_start_pos;
    g_lex.line_no = sp->line_no;
    g_lex.tok_line = sp->tok_line;
    g_lex.tok = sp->tok;

    s_replay_span = sp;
    s_replay_enum = NULL;
    /* Drive the declaration through the declaration codegen.  Initializer
     * expressions are emitted via ast_capture_initializer_expr, which builds into the
     * isolated g_ast_init_arena and so never disturbs the shared g_ast_arena
     * that still holds the surrounding AST statement's pending sibling nodes. */
    if (g_lex.tok.kind == TOK_STATIC_ASSERT) {
        parse_static_assert_decl();
    } else if (g_lex.tok.kind == TOK_TYPEDEF) {
        parse_typedef_decl();
    } else {
        int t;
        int is_static_local;
        g_decl.is_extern = 0;
        is_static_local = (g_lex.tok.kind == TOK_STATIC);
        t = parse_base_type();
        if (g_lex.tok.kind == ';')
            next_token();
        else if (is_static_local)
            scan_static_local_decl_after_type(t);
        else
            parse_local_decl_after_type(t);
    }

    s_replay_span = outer_span;
    s_replay_enum = NULL;
    if (!scan_mode)
        ast_bind_replay_leave(&cursor);
    lex_restore(&_ls);
}

void ast_scan_decl_span(const struct AstNode *n)
{
    struct DeclSpan *sp = (struct DeclSpan *)n->aux;
    LexState saved = lex_save();

    g_lex.posi = sp->posi;
    g_lex.tok_start_pos = sp->tok_start_pos;
    g_lex.line_no = sp->line_no;
    g_lex.tok_line = sp->tok_line;
    g_lex.tok = sp->tok;

    if (g_lex.tok.kind == TOK_STATIC_ASSERT) {
        parse_static_assert_decl();
    } else if (g_lex.tok.kind == TOK_TYPEDEF) {
        parse_typedef_decl();
    } else {
        int type;
        int is_static_local;

        g_decl.is_extern = 0;
        is_static_local = (g_lex.tok.kind == TOK_STATIC);
        type = parse_base_type();
        if (g_lex.tok.kind == ';')
            next_token();
        else if (is_static_local)
            scan_static_local_decl_after_type(type);
        else
            scan_local_decl_after_type(type);
    }
    lex_restore(&saved);
}

/* Block declarations being built, innermost last, and for each enum
 * constant a block declaration defined, how many of them were open then.
 * A reference to such a constant folds to its value while the AST is built:
 * lowering runs before the block's declarations are replayed, and the
 * constants leave scope with the block. A later block declaration of the
 * same name shadows the constant, so its references are left alone. */
static const struct AstNode **ast_block_decls;
static int ast_block_decl_capacity;
static int ast_block_enum_floor = -1;
static int ast_block_enum_decl_depth[MAX_ENUM_CONSTS];
static int ast_block_enum_bind_mark[MAX_ENUM_CONSTS];
/* Where a constant starts to hide its name, for those of the span that
 * ast_decl_span_bind_tags bound last (from ast_span_enum_first on). */
static long ast_block_enum_visible[MAX_ENUM_CONSTS];
static int ast_span_enum_first;

static void ast_block_decl_push(const struct AstNode *decl)
{
    if (ast_block_decl_count >= ast_block_decl_capacity) {
        int capacity = ast_block_decl_capacity > 0 ?
            ast_block_decl_capacity * 2 : 256;
        const struct AstNode **grown;

        grown = (const struct AstNode **)realloc(
            (void *)ast_block_decls, (size_t)capacity * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory recording block declarations");
        ast_block_decls = grown;
        ast_block_decl_capacity = capacity;
    }
    ast_block_decls[ast_block_decl_count++] = decl;
}

/* What the tags pass registered for each tag body of the declaration span it
 * walked, so the bind can skip the body and bind the declarators. Enumerators
 * have no definition entry to find by position, so the proof is recorded here,
 * where they are registered: the generation and token position of the body's
 * brace, the tag or the range of enumerators it registered, and whether it
 * stands where a base type does and registered without a diagnostic. */
struct AstBodyProof {
    long pos;
    long gen;
    int kind;                   /* 0 struct, 1 union, 2 enum */
    int clean;                  /* no diagnostic while registering */
    int sid;
    int first;
    int count;
    int type_names;             /* base types the body parsed: they reset g_decl */
    DeclState after;            /* g_decl once they have, with the base type read */
    int was_enum;
};

static struct AstTagProof {
    const struct AstNode *owner;
    int n;
    int in_initializer;         /* an initializer, which the bind skips, has a body */
    int failed;
    int probed;                 /* a probe registered the tags of later declarations */
    int capacity;
    struct AstBodyProof *e;
} s_proof;

int g_bind_tag_skip;

/* A narrowing probe that runs while a span is bound builds later declarations:
 * it must parse their tag bodies, leave the proof of the span alone, and forget
 * the functions they declare, which their own spans declare again. Probes do not
 * nest. */
static struct AstTagProof s_probed_proof;
static int s_probed_tag_skip;
static int s_probed_nglobals;

void ast_bind_probe_enter(const struct AstArena *ar)
{
    s_probed_proof = s_proof;
    s_probed_tag_skip = g_bind_tag_skip;
    s_probed_nglobals = nglobals;
    memset(&s_proof, 0, sizeof(s_proof));
    g_bind_tag_skip = 0;
    ast_bind_session_open(ar);
}

void ast_bind_probe_leave(void)
{
    ast_bind_session_close();
    free(s_proof.e);
    s_proof = s_probed_proof;
    s_proof.probed = 1;
    g_bind_tag_skip = s_probed_tag_skip;
    drop_globals_from(s_probed_nglobals);
}

static void ast_proof_note(long pos, int kind, int clean,
                           int type, int first, int count, int type_names,
                           const DeclState *after, int was_enum)
{
    struct AstBodyProof *p;

    if (s_proof.n == s_proof.capacity) {
        int capacity = s_proof.capacity != 0 ? s_proof.capacity * 2 : 8;

        p = (struct AstBodyProof *)realloc(s_proof.e, (size_t)capacity * sizeof(*p));
        if (p == NULL)
            fatal("out of memory");
        s_proof.e = p;
        s_proof.capacity = capacity;
    }
    p = &s_proof.e[s_proof.n++];
    p->pos = pos;
    p->gen = g_src_generation;
    p->kind = kind;
    p->clean = clean;
    p->sid = kind != 2 && (type & TYPE_STRUCT) && type_ptr_depth(type) == 0
                 ? type_struct_id(type) : 0;
    p->first = first;
    p->count = count;
    p->type_names = type_names;
    p->after = *after;
    p->was_enum = was_enum;
}

/* Binds the tags and enum constants a block declaration defines. Replay does
 * so again later, finding each tag by its definition position, but type names
 * and constant expressions built before then must already see them. */
static void ast_decl_span_bind_tags(struct AstArena *ar, const struct AstNode *n)
{
    struct DeclSpanSave save;
    int depth = 0;
    int initializer = 0;

    ast_span_enum_first = nenum_consts;
    s_proof.owner = NULL;
    s_proof.n = 0;
    s_proof.in_initializer = 0;
    if (!ast_decl_span_seek_any(n, &save))
        return;
    if (g_lex.tok.kind == TOK_TYPEDEF) {
        ast_decl_span_restore(&save);
        return;
    }
    s_proof.owner = n;
    while (g_lex.tok.kind != TOK_EOF) {
        if (g_lex.tok.kind == TOK_ENUM || g_lex.tok.kind == TOK_STRUCT ||
            g_lex.tok.kind == TOK_UNION) {
            LexState at = lex_save();
            int kw = g_lex.tok.kind;

            next_token();
            if (g_lex.tok.kind == TOK_ID)
                next_token();
            if (g_lex.tok.kind == '{') {
                DeclState saved_decl = g_decl;
                long body_pos = g_lex.tok_start_pos;
                int diagnostics = g_diag_error_count;
                int enum_first = nenum_consts;
                int calls = g_base_type_calls;
                int was_enum;
                DeclState after;
                int base;

                lex_restore(&at);
                /* `char c[sizeof(x)]` may name a local of an open block. */
                g_bind_overlay_on = ast_bind_building(ar);
                base = parse_base_type();
                g_bind_overlay_on = 0;
                after = g_decl;
                was_enum = g_parse_type_was_enum;
                g_decl = saved_decl;
                if (initializer)
                    s_proof.in_initializer = 1;
                else
                    ast_proof_note(body_pos, kw == TOK_ENUM ? 2 : kw == TOK_UNION,
                                   g_diag_error_count == diagnostics, base,
                                   enum_first, nenum_consts - enum_first,
                                   g_base_type_calls - calls - 1, &after, was_enum);
                continue;
            }
        }
        if (depth == 0 && (g_lex.tok.kind == '=' || g_lex.tok.kind == ','))
            initializer = g_lex.tok.kind == '=';
        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' ||
            g_lex.tok.kind == '{')
            depth++;
        else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' ||
                 g_lex.tok.kind == '}') {
            if (depth > 0)
                depth--;
        } else if (g_lex.tok.kind == ';' && depth == 0)
            break;
        next_token();
    }
    ast_decl_span_restore(&save);
}

void ast_note_enum_const(int index)
{
    ast_block_enum_decl_depth[index] = ast_block_decl_count;
    ast_block_enum_bind_mark[index] = ast_bind_scope_mark();
    ast_block_enum_visible[index] = g_lex.tok_start_pos;
}

/* Records the type of a declarator that the walk below just named. An array of
 * several dimensions or of an array typedef stays untyped. */
static void ast_decl_span_note_type(const struct AstNode *n, const char *name, int type)
{
    struct DeclBinding *binding = ((struct DeclSpan *)n->aux)->bindings;

    while (binding != NULL && strcmp(binding->name, name) != 0)
        binding = binding->next;
    if (binding == NULL || g_typedef_array_len != 0 || g_typedef_is_func)
        return;
    if (g_lex.tok.kind == '[') {
        int depth = 0;

        do {
            depth += (g_lex.tok.kind == '[') - (g_lex.tok.kind == ']');
            next_token();
        } while (depth > 0 && g_lex.tok.kind != TOK_EOF);
        if (g_lex.tok.kind == '[')
            return;
        type = type_add_ptr(type);
    }
    binding->value_type = type;
}

/* Declares the functions a block declaration names (`int f(int), x;`) while
 * the AST is built, so the calls that follow in the block are typed by the
 * prototype, and records the types of the plain objects beside them. A for-init
 * or static declaration declares no function. Replay declares them again,
 * finding the same symbols. Declarators of the plain `name(` form and functions
 * returning a pointer to function (`T (*name(params))(...)`) are walked; other
 * objects and parenthesised declarators are skipped over. */
static void ast_decl_span_bind_names(const struct AstNode *n, int functions)
{
    struct DeclSpanSave save;
    DeclState saved_decl = g_decl;
    int base;
    int is_volatile;
    int pointee_is_volatile;
    unsigned int volatile_mask;

    if (!ast_decl_span_seek_any(n, &save))
        return;
    /* A span that defines a tag was already given its tags by
     * ast_decl_span_bind_tags; parsing its base type again would define
     * the enumerators twice. */
    if (g_lex.tok.kind == TOK_STATIC_ASSERT || g_lex.tok.kind == TOK_TYPEDEF ||
        ((const struct DeclSpan *)n->aux)->defines_tag)
        goto done;
    functions = functions && g_lex.tok.kind != TOK_STATIC;
    g_decl.is_extern = 0;
    base = parse_base_type();
    is_volatile = g_decl.is_volatile;
    pointee_is_volatile = g_decl.pointee_is_volatile;
    volatile_mask = g_decl.pointee_volatile_mask;
    while (g_lex.tok.kind != ';' && g_lex.tok.kind != TOK_EOF) {
        int type = base;
        int depth = 0;

        g_decl.is_volatile = is_volatile;
        g_decl.pointee_is_volatile = pointee_is_volatile;
        g_decl.pointee_volatile_mask = volatile_mask;
        while (accept('*')) {
            advance_pointer_qualifiers();
            type = type_add_ptr(type);
        }
        if (g_lex.tok.kind == TOK_ID) {
            char name[64];

            strncpy(name, g_lex.tok.text, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
            next_token();
            if (g_lex.tok.kind != '(')
                ast_decl_span_note_type(n, name, type);
            else if (functions)
                declare_block_function(name, type, 0);
        } else if (functions && g_lex.tok.kind == '(') {
            char name[64];
            int is_funcret;

            if (parse_block_funcptr_declarator(&type, name, sizeof(name), &is_funcret) &&
                is_funcret)
                declare_block_function(name, type, 1);
        }
        while (g_lex.tok.kind != TOK_EOF &&
               (depth > 0 || (g_lex.tok.kind != ',' && g_lex.tok.kind != ';'))) {
            if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' ||
                g_lex.tok.kind == '{')
                depth++;
            else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' ||
                     g_lex.tok.kind == '}')
                depth--;
            next_token();
        }
        if (!accept(','))
            break;
    }
done:
    g_decl = saved_decl;
    ast_decl_span_restore(&save);
}

/* The proof entry for the tag body whose brace is the current token, NULL
 * unless the tags pass noted exactly one body there in this generation. */
static const struct AstBodyProof *ast_proof_find(void)
{
    const struct AstBodyProof *found = NULL;
    int i;

    for (i = 0; i < s_proof.n; ++i)
        if (s_proof.e[i].pos == g_lex.tok_start_pos &&
            s_proof.e[i].gen == g_src_generation) {
            if (found != NULL)
                return NULL;
            found = &s_proof.e[i];
        }
    return found;
}

/* Consumes a tag body, from its '{' through the token after its '}', and says
 * whether the proof stands for it: an enum's enumerators must be among those
 * the proof registered, in order (ones nested in a value are registered too).
 * The clean parse registered inner tags and checked static assertions. */
static int ast_skip_tag_body(const struct AstBodyProof *p)
{
    int depth = 0;
    int paren = 0;
    int named = 0;
    int want_name = 0;
    int ok = p != NULL;

    for (;;) {
        int kind = g_lex.tok.kind;
        int was_name = want_name;

        if (kind == TOK_EOF) {
            ok = 0;
            break;
        }
        want_name = 0;
        if (kind == '{') {
            depth++;
            want_name = depth == 1;
        } else if (kind == '}') {
            if (--depth == 0) {
                next_token();
                break;
            }
        } else if (kind == '(' || kind == '[')
            paren++;
        else if (kind == ')' || kind == ']')
            paren--;
        else if (kind == ',' && depth == 1 && paren == 0)
            want_name = 1;
        else if (kind == TOK_ID && was_name && depth == 1 && paren == 0 &&
                   p != NULL && p->kind == 2) {
            while (named < p->count &&
                   strcmp(enum_const_names[p->first + named], g_lex.tok.text) != 0)
                named++;
            if (named++ >= p->count)
                ok = 0;
        }
        next_token();
    }
    return ok;
}

/* A base type in a body (a member's, or one an enumerator's value names) resets
 * the declaration's flags, which a parsed body leaves as the last one set. */
static void ast_proof_state_after(const struct AstBodyProof *p)
{
    if (p->type_names == 0)
        return;
    g_decl.is_inline = p->after.is_inline;
    g_decl.is_noreturn = p->after.is_noreturn;
    g_decl.is_fastcall = p->after.is_fastcall;
    g_decl.is_const = p->after.is_const;
    g_decl.bank_typedef_const = p->after.bank_typedef_const;
    g_decl.is_register = p->after.is_register;
    g_parse_type_was_enum = p->was_enum;
}

/* The struct id the tags pass registered for the body at the current '{' (of
 * an unnamed struct or union if `name` is NULL, whose passes share one id), or
 * 0, and the body consumed either way (see g_bind_tag_skip). The entry is
 * found by definition position and checked against everything the proof and
 * the replay would otherwise establish; nothing is written. */
int ast_bind_skip_struct_body(const char *name, int is_union)
{
    const struct AstBodyProof *p = ast_proof_find();
    int sid = 0;

    if (p != NULL && p->kind == (is_union ? 1 : 0) &&
        p->clean && p->sid > 0 && p->sid <= nstruct_defs) {
        const struct StructDef *sd = &struct_defs[p->sid - 1];
        int hits = 0;
        int i;

        for (i = 0; i < nstruct_defs; ++i)
            if (struct_defs[i].definition_generation == g_src_generation &&
                struct_defs[i].definition_pos == g_lex.tok_start_pos &&
                !struct_defs[i].definition_had_errors)
                hits++;
        if (hits == 1 && sd->definition_generation == g_src_generation &&
            sd->definition_pos == g_lex.tok_start_pos && sd->is_complete &&
            !sd->definition_had_errors && sd->is_union == is_union &&
            (name == NULL ? sd->local_anon :
             sd->scope_depth == current_tag_scope_depth() && strcmp(sd->name, name) == 0))
            sid = p->sid;
    }
    if (!ast_skip_tag_body(sid > 0 ? p : NULL))
        sid = 0;
    if (sid > 0)
        ast_proof_state_after(p);
    if (sid == 0)
        s_proof.failed = 1;
    return sid;
}

int ast_bind_skip_enum_body(void)
{
    const struct AstBodyProof *p = ast_proof_find();
    int ok = p != NULL && p->kind == 2 && p->clean &&
             p->count >= 0 && p->first + p->count <= nenum_consts;

    if (!ast_skip_tag_body(ok ? p : NULL))
        ok = 0;
    if (ok)
        ast_proof_state_after(p);
    if (!ok)
        s_proof.failed = 1;
    return ok;
}

/* Why a span that defines tags is not bound, NULL when the tags pass left
 * proof the bind can rely on. */
static const char *ast_tag_span_cause(const struct AstNode *n)
{
    int i;

    if (s_proof.owner != n || (s_proof.n == 0 && !s_proof.in_initializer))
        return "no_proof";
    if (s_proof.n == 0)
        return NULL;
    for (i = 0; i < s_proof.n; ++i)
        if (!s_proof.e[i].clean)
            return "unclean";
    for (i = 0; i < s_proof.n; ++i)
        if (s_proof.e[i].gen != g_src_generation)
            return "generation";
    return NULL;
}

/* Whether a declarator of the span before `pos`, or the one there, is `name`. */
static int decl_span_binds(const struct DeclSpan *sp, const char *name, long pos)
{
    const struct DeclBinding *binding;

    for (binding = sp->bindings; binding != NULL; binding = binding->next)
        if (binding->pos <= pos && strcmp(binding->name, name) == 0)
            return 1;
    return 0;
}

/* Records DeclSpan::enum_uses, once the enumerators of the span are known. */
static void ast_decl_span_note_enum_uses(struct AstArena *ar, const struct AstNode *n)
{
    struct DeclSpan *sp = (struct DeclSpan *)n->aux;
    struct DeclEnumUse **tail;
    struct DeclSpanSave save;
    int depth = 0;
    int prev_kind = 0;
    long value;

    if (nenum_consts <= enum_file_count || !ast_decl_span_seek_any(n, &save))
        return;
    tail = &sp->enum_uses;
    while (g_lex.tok.kind != TOK_EOF && (depth > 0 || g_lex.tok.kind != ';')) {
        int kind = g_lex.tok.kind;

        if (kind == '(' || kind == '[' || kind == '{')
            ++depth;
        else if (kind == ')' || kind == ']' || kind == '}')
            --depth;
        else if (kind == TOK_ID && prev_kind != '.' && prev_kind != TOK_ARROW &&
                 ast_span_enum_value(g_lex.tok.text, g_lex.tok_start_pos, &value) &&
                 (find_sym(g_lex.tok.text) != NULL ||
                  ast_bind_overlay_find(g_lex.tok.text) != NULL) &&
                 !decl_span_binds(sp, g_lex.tok.text, g_lex.tok_start_pos)) {
            struct DeclEnumUse *use = ast_arena_alloc(ar, sizeof(*use));

            use->next = NULL;
            use->pos = g_lex.tok_start_pos;
            use->value = value;
            *tail = use;
            tail = &use->next;
        }
        prev_kind = kind;
        next_token();
    }
    ast_decl_span_restore(&save);
}

/* Skips the initializer of a declarator, if any, up to the ',' or ';' after it. */
static void ast_skip_declarator_tail(void)
{
    int depth = 0;

    while (g_lex.tok.kind != TOK_EOF &&
           !(depth == 0 && (g_lex.tok.kind == ',' || g_lex.tok.kind == ';'))) {
        depth += (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{') -
                 (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}');
        next_token();
    }
}

/* Binds the declarators from the current token to the ';' and adds their records
 * to the span. Returns 0 when one could not be read. */
static int ast_bind_declarators(struct DeclSpan *sp, const struct DeclBase *base,
                                int is_static, int for_init, int *has_vla)
{
    struct AstBoundDecl **tail = &sp->bound;
    struct LocalDeclResult r;
    int index = 0;

    while (*tail != NULL) {
        tail = &(*tail)->next;
        index++;
    }
    do {
        enum DeclResolveStatus status = is_static
            ? decl_resolve_static_declarator(ast_bind_env(), base, &r)
            : decl_resolve_declarator(ast_bind_env(), base, DECL_MODE_BIND, &r);

        if (status == DECL_RESOLVE_ABORT || status == DECL_RESOLVE_STOP)
            return 0;
        *tail = ast_bind_record_new(index++, &r, status, is_static, for_init);
        *has_vla |= (*tail)->view.is_vla;
        tail = &(*tail)->next;
        ast_skip_declarator_tail();
    } while (accept(','));
    return g_lex.tok.kind == ';';
}

/* Resolves the declarators of a block or for-init declaration once, at AST
 * build, and keeps the results on the span for the replay to publish under
 * their ids (dcc_ast_bind_audit.c). The parser state, the lexer and the
 * symbol tables are left exactly as found: initializers are skipped without
 * being parsed, typedefs and static assertions are not bound. A span that
 * defines one enum or named struct or union tag is: the tags pass registered
 * it, so its body is skipped (g_bind_tag_skip) instead of parsed, and any
 * doubt abandons the span to the barrier it was before. */
static void ast_decl_span_bind(struct AstArena *ar, const struct AstNode *n, int scope_mark,
                               int for_init)
{
    struct DeclSpan *sp;
    struct DeclSpanSave save;
    struct DeclBase decl_base;
    int is_static;
    int ok = 1;
    int base;
    int saved_switch_depth = ast_switch_depth;
    int saved_decl_count = ast_block_decl_count;
    int saved_enum_floor = ast_block_enum_floor;
    const struct AstNode **saved_decls = NULL;
    const char *cause = NULL;
    int tag_pre = -1;
    int enum_span = 0;
    int has_vla = 0;
    unsigned long digest = 0;

    if (!ast_bind_building(ar))
        return;
    if (!ast_decl_span_seek_any(n, &save)) {
        ast_bind_barrier(NULL);
        return;
    }
    sp = (struct DeclSpan *)n->aux;
    if (sp->defines_tag && g_lex.tok.kind != TOK_STATIC_ASSERT &&
        g_lex.tok.kind != TOK_TYPEDEF) {
        cause = ast_tag_span_cause(n);
        if (cause != NULL)
            bind_stat_join("S2e8", "span_fallback", cause);
    }
    if (g_lex.tok.kind == TOK_STATIC_ASSERT || g_lex.tok.kind == TOK_TYPEDEF ||
        (sp->defines_tag && cause != NULL)) {
        sp->bind_state = 2;
        sp->no_object = !sp->defines_tag || g_lex.tok.kind == TOK_STATIC_ASSERT ||
                        (g_lex.tok.kind == TOK_TYPEDEF && ast_tag_span_cause(n) == NULL);
        ast_bind_barrier(n);
        bind_stat("S2c1.bind_skipped_span");
        ast_decl_span_restore(&save);
        return;
    }
    if (sp->defines_tag && s_proof.n != 0) {
        tag_pre = ast_bind_scope_mark();
        enum_span = s_proof.e[0].kind == 2;
        s_proof.failed = 0;
        s_proof.probed = 0;
    }
    /* The narrowing probes build statements while this block is still being
     * built; replay runs them with no block open, so hide the open block state
     * from them and put it back afterwards. */
    if (saved_decl_count > 0) {
        saved_decls = (const struct AstNode **)malloc(
            (size_t)saved_decl_count * sizeof(*saved_decls));
        if (saved_decls == NULL)
            fatal("out of memory");
        memcpy((void *)saved_decls, (const void *)ast_block_decls,
               (size_t)saved_decl_count * sizeof(*saved_decls));
    }
    ast_switch_depth = AST_SWITCH_NEST_MAX + 1;
    ast_block_decl_count = 0;
    ast_block_enum_floor = -1;
    ast_bind_begin(scope_mark);
    g_decl.is_extern = 0;
    is_static = g_lex.tok.kind == TOK_STATIC;
    if (tag_pre >= 0) {
        digest = ast_bind_audit_enabled() ? ast_bind_tables_digest() : 0;
        g_bind_tag_skip = 1;
    }
    base = parse_base_type();
    if (tag_pre >= 0 && g_lex.tok.kind == ';') {
        ok = 0;
        sp->no_object = !s_proof.failed;
        bind_stat("S2e8.span_fallback.tag_only");
    }
    if (ok && g_lex.tok.kind != ';') {
        decl_base_capture(&decl_base, base);
        ok = ast_bind_declarators(sp, &decl_base, is_static, for_init, &has_vla);
    }
    if (tag_pre >= 0) {
        g_bind_tag_skip = 0;
        if (ast_bind_audit_enabled() && !s_proof.probed &&
            digest != ast_bind_tables_digest())
            fatal("bind audit: skipping a tag body changed the tag, field or enum tables");
        if (s_proof.failed) {
            ok = 0;
            bind_stat("S2e8.span_fallback.skip_failed");
        }
    }
    ast_bind_end();
    if (has_vla)
        current_function_has_vla = 1;
    if (saved_decls != NULL) {
        memcpy((void *)ast_block_decls, (const void *)saved_decls,
               (size_t)saved_decl_count * sizeof(*saved_decls));
        free((void *)saved_decls);
    }
    ast_block_decl_count = saved_decl_count;
    ast_block_enum_floor = saved_enum_floor;
    ast_switch_depth = saved_switch_depth;
    sp->bind_state = ok ? 1 : 2;
    if (tag_pre >= 0) {
        if (ok) {
            bind_stat(enum_span ? "S2e8.span_bound_enum" : "S2e8.span_bound_struct");
        } else
            ast_bind_span_abandon(tag_pre, n);
    } else if (!ok)
        ast_bind_barrier(n);
    bind_stat(ok ? "S2c1.bind_spans" : "S2c1.bind_gave_up");
    ast_decl_span_restore(&save);
}

/* 1 when constant `index` was declared at the top of the function, by a
 * declaration that hides a file-scope object of the same name. The replay of a
 * nested block has no record of an `extern` that hides the constant again, so
 * the object is kept there. */
static int ast_function_enum_hides_global(int index, const char *name)
{
    const struct Sym *global;

    if (index < enum_file_count ||
        (!g_bind_overlay_on && g_func_pass.scope_depth > 1) ||
        find_local(name) != NULL)
        return 0;
    global = find_global(name);
    return global != NULL && global->storage != SC_FUNC;
}

/* The value of the enum constant `index`, if `name` names it here: no block
 * declaration before number `decls` hides it. */
static int ast_block_enum_value_of(int index, const char *name, int decls, long *value)
{
    int in_block = ast_block_enum_floor >= 0 && index >= ast_block_enum_floor;
    int i;

    if (index < 0 || (!in_block && !ast_function_enum_hides_global(index, name)))
        return 0;
    for (i = in_block ? ast_block_enum_decl_depth[index] : 0; i < decls; ++i)
        if (ast_decl_unbound_may_declare(ast_block_decls[i], name)) {
            bind_stat("A10.block_enum_shadowed");
            return 0;
        }
    *value = enum_const_values[index];
    if (ast_bind_declares_ident(name, in_block ? ast_block_enum_bind_mark[index] : 0)) {
        bind_stat("A10.block_enum_shadowed");
        return 0;
    }
    return 1;
}

static int ast_block_enum_value(const char *name, long *value)
{
    return ast_block_enum_value_of(find_enum_const(name), name, ast_block_decl_count, value);
}

/* The same at `pos` in the span whose tags were bound last: a constant of the
 * span is not visible before the end of its own value. */
static int ast_span_enum_value(const char *name, long pos, long *value)
{
    int index = find_enum_const(name);

    if (index < ast_span_enum_first)
        return ast_block_enum_value(name, value);
    while (index >= 0 && ((index >= ast_span_enum_first && ast_block_enum_visible[index] > pos) ||
                          strcmp(enum_const_names[index], name) != 0))
        --index;
    return ast_block_enum_value_of(index, name, ast_block_decl_count -
                                   (index < ast_span_enum_first), value);
}

static const struct DeclBinding *ast_block_decl_find(const char *name)
{
    int i;

    for (i = ast_block_decl_count - 1; i >= 0; --i) {
        const struct DeclSpan *span = ast_block_decls[i]->aux;
        const struct DeclBinding *binding;

        /* The declaration being read hides nothing before its declarator:
         * `struct { char q[sizeof z]; } z;` measures an outer z. */
        for (binding = span->bindings; binding != NULL; binding = binding->next)
            if (binding->pos <= g_lex.tok_start_pos && strcmp(binding->name, name) == 0)
                return binding;
    }
    return NULL;
}

static const struct DeclBinding *ast_block_decl_binding(const char *name)
{
    const struct DeclBinding *binding = ast_block_decl_find(name);

    if (binding != NULL)
        bind_stat("A3.binding_hit");
    return binding;
}

/* The source position of the innermost pending declaration of `name` that
 * precedes the current token, or -1. The specifiers of a declaration come before
 * the name it declares, so `T T;` still finds the typedef. */
long ast_block_decl_pos(const char *name)
{
    int i;

    for (i = ast_block_decl_count - 1; i >= 0; --i) {
        const struct DeclSpan *span = ast_block_decls[i]->aux;
        const struct DeclBinding *binding;

        for (binding = span->bindings; binding != NULL; binding = binding->next)
            if (binding->pos < g_lex.tok_start_pos && strcmp(binding->name, name) == 0)
                return binding->pos;
    }
    return -1;
}

static int ast_block_decl_hides(const char *name)
{
    return ast_block_decl_binding(name) != NULL;
}

static int ast_block_decl_is_array(const char *name)
{
    const struct DeclBinding *binding = ast_block_decl_binding(name);
    if (binding != NULL && binding->is_array) {
        bind_stat("A3.is_array_hit");
        return 1;
    }
    return 0;
}

static void ast_decl_span_add_binding(struct AstArena *ar, struct DeclSpan *sp,
                                      const char *name, long pos, int type, int is_array)
{
    struct DeclBinding *binding = ast_arena_alloc(ar, sizeof(*binding));

    binding->name = name;
    binding->pos = pos;
    note_typedef_hider(name);
    binding->is_array = is_array;
    binding->value_type = is_array ? type_add_ptr(type) : type;
    binding->next = sp->bindings;
    sp->bindings = binding;
}

/* Binds the declaration that was just read into `child`, a span of an open block. */
static void ast_decl_span_enter(struct AstArena *ar, struct AstNode *child, int bind_mark)
{
    ast_decl_span_bind_tags(ar, child);
    ast_decl_span_note_enum_uses(ar, child);
    ast_decl_span_bind_names(child, 1);
    ast_decl_span_bind(ar, child, bind_mark, 0);
}

/* A look-ahead over the rest of a block binds the declarations it reads for the
 * statements that follow: the first function the one at the lexer, the second
 * `name`, whose declarator was just read, and the declarators after it.
 * ast_lookahead_decls_end drops them. */
int ast_lookahead_decl(struct AstArena *ar, int bind_mark)
{
    struct AstNode *decl = ast_build_decl_span(ar);

    if (decl == NULL)
        return 0;
    ast_block_decl_push(decl);
    ast_decl_span_enter(ar, decl, bind_mark);
    return 1;
}

int ast_lookahead_siblings(struct AstArena *ar, const char *name, int type, int arrlen,
                           int total_elems, int bind_mark)
{
    struct AstNode *decl = ast_new(ar, AST_DECL);
    struct DeclSpan *sp = (struct DeclSpan *)ast_arena_alloc(ar, sizeof(*sp));
    struct LocalDeclResult r;
    struct DeclBase base;
    const struct AstBoundDecl *rec;
    int has_vla = 0;
    int ok = 1;
    int dim;

    memset(sp, 0, sizeof(*sp));
    memset(&r, 0, sizeof(r));
    decl->aux = sp;
    snprintf(r.source_name, sizeof(r.source_name), "%s", name);
    r.type = type;
    r.arrlen = arrlen;
    r.total_elems = total_elems;
    r.s3p1_pos = g_lex.tok_start_pos - 1;
    decl_snapshot_globals(&r);
    /* Only an int is looked ahead for, or an array typedef of it. */
    g_base_ctype = ct_from_code(type);
    for (dim = g_typedef_array_dim_count; dim-- > 0;)
        g_base_ctype = ct_array(g_base_ctype, g_typedef_array_dims[dim]);
    decl_base_capture(&base, type);
    ast_bind_begin(bind_mark);
    sp->bound = ast_bind_record_new(0, &r, DECL_RESOLVE_OBJECT, 0, 0);
    ast_skip_declarator_tail();
    if (accept(','))
        ok = ast_bind_declarators(sp, &base, 0, 0, &has_vla);
    ast_bind_end();
    sp->bind_state = ok ? 1 : 2;
    for (rec = sp->bound; rec != NULL; rec = rec->next)
        ast_decl_span_add_binding(ar, sp, ast_arena_strdup(ar, rec->r.source_name),
                                  rec->r.s3p1_pos, 0, rec->view.is_array);
    ast_block_decl_push(decl);
    if (ok)
        next_token();
    return ok;
}

/* The enumerators of the look-ahead are those of a block of its own. */
static int s_lookahead_enum_floor;

int ast_lookahead_decls_begin(void)
{
    s_lookahead_enum_floor = ast_block_enum_floor;
    if (ast_block_enum_floor < 0)
        ast_block_enum_floor = nenum_consts;
    return ast_block_decl_count;
}

void ast_lookahead_decls_end(int mark)
{
    ast_block_enum_floor = s_lookahead_enum_floor;
    ast_block_decl_count = mark;
}

static int ast_block_decl_value_type(const char *name)
{
    const struct DeclBinding *binding = ast_block_decl_find(name);

    return binding != NULL ? binding->value_type : 0;
}

/* Build a brace-delimited block `{ stmt* }`.  Local declarations (and
 * typedefs) are captured as AST_DECL span nodes that the emitter re-runs
 * through declaration codegen, so the symbol scope/frame the
 * frame-sizing scan built is reproduced exactly.  Declines (NULL) on any
 * unsupported child statement or a truncated declaration.  An empty block
 * `{}` is accepted (emits only a balanced enter/leave scope). */
static struct AstNode *ast_build_compound_stmt(struct AstArena *ar)
{
    struct AstNode *n;
    int typedef_base = enter_typedef_scope();
    int enum_base = nenum_consts;
    int decl_base = ast_block_decl_count;
    int enum_floor = ast_block_enum_floor;
    int enum_scope = enum_scope_base;
    int bind_mark = ast_bind_scope_mark();
    long open_pos = g_lex.tok_start_pos;

    if (ast_block_enum_floor < 0)
        ast_block_enum_floor = nenum_consts;
    enum_scope_base = nenum_consts;
    enter_tag_scope();
    next_token();                        /* consume '{' */
    n = ast_new(ar, AST_COMPOUND);

    while (g_lex.tok.kind != '}' && g_lex.tok.kind != TOK_EOF) {
        struct AstNode *child;

        /* A typedef or any declaration is captured as a span and re-emitted
         * by declaration codegen at emit time (which rebuilds
         * locals[] / frame offsets identically to the frame-sizing scan). */
        if (g_lex.tok.kind == TOK_STATIC_ASSERT || g_lex.tok.kind == TOK_TYPEDEF || starts_type()) {
            int is_typedef = g_lex.tok.kind == TOK_TYPEDEF;
            child = ast_build_decl_span(ar);
            if (child == NULL)
                goto fail;
            ast_block_decl_push(child);
            if (is_typedef) {
                /* Later expressions and declarations need the block's type
                 * names while the AST is built, before declaration replay. */
                DeclState saved_decl = g_decl;
                ast_scan_decl_span(child);
                g_decl = saved_decl;
            } else {
                ast_decl_span_enter(ar, child, bind_mark);
            }
            ast_list_push(ar, n, child);
            continue;
        }

        child = ast_build_stmt(ar);
        if (child == NULL)
            goto fail;
        ast_list_push(ar, n, child);
    }

    if (g_lex.tok.kind != '}')
        goto fail;
    n->end_file = ast_arena_strdup(ar, g_lex.tok.file[0] ? g_lex.tok.file :
                                   (input_name ? input_name : "<input>"));
    n->end_line = g_lex.tok_line;
    s3p1_span(open_pos, g_lex.tok_start_pos);
    next_token();                        /* consume '}' */
    leave_tag_scope();
    leave_typedef_scope(typedef_base);
    nenum_consts = enum_base;
    ast_block_decl_count = decl_base;
    ast_block_enum_floor = enum_floor;
    enum_scope_base = enum_scope;
    ast_bind_scope_release(bind_mark);
    return n;

fail:
    leave_tag_scope();
    leave_typedef_scope(typedef_base);
    nenum_consts = enum_base;
    ast_block_decl_count = decl_base;
    ast_block_enum_floor = enum_floor;
    enum_scope_base = enum_scope;
    ast_bind_scope_release(bind_mark);
    return NULL;
}

/* Build one statement from the current lexer position.  Returns NULL (without
 * committing to a partial parse for unrecognised leads).  In normal codegen a
 * NULL result is reported as an unsupported AST shape. */
static struct AstNode *ast_build_stmt_at_depth(struct AstArena *ar);

/* Statement bodies and blocks nest through here; past this depth the
 * statement is rejected rather than overflowing the host stack. */
struct AstNode *ast_build_stmt(struct AstArena *ar)
{
    static int depth;
    struct AstNode *n;

    if (depth >= 128) {
        error_here("statements nested too deeply");
        return NULL;
    }
    ++depth;
    n = ast_build_stmt_at_depth(ar);
    --depth;
    return n;
}

static struct AstNode *ast_build_stmt_at_depth(struct AstArena *ar)
{
    struct AstNode *n;
    struct Token start_tok;
    int start_line;

    start_tok = g_lex.tok;
    start_line = g_lex.tok_line;

    switch (g_lex.tok.kind) {
    case '{':          n = ast_build_compound_stmt(ar); break;
    case ';':          next_token(); n = ast_new(ar, AST_EMPTY); break;
    case TOK_RETURN:   n = ast_build_return_stmt(ar); break;
    case TOK_BREAK:    n = ast_build_jump_stmt(ar, AST_BREAK); break;
    case TOK_CONTINUE: n = ast_build_jump_stmt(ar, AST_CONTINUE); break;
    case TOK_GOTO:     n = ast_build_goto_stmt(ar); break;
    case TOK_IF:       n = ast_build_if_stmt(ar); break;
    case TOK_WHILE:    n = ast_build_while_stmt(ar); break;
    case TOK_DO:       n = ast_build_do_stmt(ar); break;
    case TOK_FOR:      n = ast_build_for_stmt(ar); break;
    case TOK_SWITCH:   n = ast_build_switch_stmt(ar); break;
    case TOK_CASE:     n = ast_build_case_stmt(ar); break;
    case TOK_DEFAULT:  n = ast_build_default_stmt(ar); break;
    case TOK_ID:       n = ast_build_label_stmt(ar); break;
    /* Expression statements that do not begin with an identifier: a deref
     * store `*p = x;`, a parenthesised expression `(expr);`, an address-of or
     * unary-led expression, or a prefix ++/-- statement.  ast_build_expr_stmt
     * declines (NULL) on anything that is not a complete `expr ;`; its caller
     * owns lexer restoration and diagnostics for an unsuccessful build. */
    case '*': case '(': case '&': case '-': case '+': case '!': case '~':
    case TOK_INC: case TOK_DEC: case TOK_SIZEOF:
    case TOK_NUM: case TOK_CHARLIT: case TOK_FLOATLIT: case TOK_STR: case TOK_WSTR:
                       n = ast_build_expr_stmt(ar); break;
    default:           return NULL;
    }

    if (n != NULL) {
        n->file = ast_arena_strdup(ar, start_tok.file[0] ? start_tok.file :
                                   (input_name ? input_name : "<input>"));
        n->line = start_line;
    }
    return n;
}

/* ------------------------------------------------------------------------- *
 * Initialisation + debug dump.
 * ------------------------------------------------------------------------- */
void ast_build_init(void)
{
    g_ast_dump_enabled = getenv("DCC_AST_DUMP") != NULL;

    ast_arena_init(&g_ast_arena);
    ast_arena_init(&g_ast_init_arena);
    ast_arena_init(&g_ast_inline_arena);
}

const char *ast_kind_name(int kind)
{
    switch (kind) {
    case AST_NONE:        return "none";
    case AST_INT_LIT:     return "int";
    case AST_FLOAT_LIT:   return "float";
    case AST_STR_LIT:     return "str";
    case AST_IDENT:       return "ident";
    case AST_CALL:        return "call";
    case AST_INDEX:       return "index";
    case AST_MEMBER:      return "member";
    case AST_UNARY:       return "unary";
    case AST_POSTFIX:     return "postfix";
    case AST_BINARY:      return "binary";
    case AST_LOGAND:      return "logand";
    case AST_LOGOR:       return "logor";
    case AST_ASSIGN:      return "assign";
    case AST_COND:        return "cond";
    case AST_CAST:        return "cast";
    case AST_COMPOUND_LITERAL: return "compound-literal";
    case AST_COMMA:       return "comma";
    case AST_SIZEOF_EXPR: return "sizeof-expr";
    case AST_SIZEOF_TYPE: return "sizeof-type";
    case AST_EXPR_STMT:   return "expr-stmt";
    case AST_COMPOUND:    return "compound";
    case AST_DECL:        return "decl";
    case AST_IF:          return "if";
    case AST_WHILE:       return "while";
    case AST_DOWHILE:     return "do-while";
    case AST_FOR:         return "for";
    case AST_SWITCH:      return "switch";
    case AST_CASE:        return "case";
    case AST_DEFAULT:     return "default";
    case AST_RETURN:      return "return";
    case AST_BREAK:       return "break";
    case AST_CONTINUE:    return "continue";
    case AST_GOTO:        return "goto";
    case AST_LABEL:       return "label";
    case AST_EMPTY:       return "empty";
    case AST_VA_START:    return "va-start";
    case AST_VA_ARG:      return "va-arg";
    case AST_VA_END:      return "va-end";
    case AST_VA_COPY:     return "va-copy";
    default:              return "?";
    }
}

void ast_dump(const struct AstNode *n, int depth)
{
    int i;
    if (n == NULL) {
        for (i = 0; i < depth; i++)
            fputs("  ", stderr);
        fputs("<null>\n", stderr);
        return;
    }
    for (i = 0; i < depth; i++)
        fputs("  ", stderr);
    fprintf(stderr, "%s", ast_kind_name(n->kind));
    if (n->kind == AST_INT_LIT)
        fprintf(stderr, " %ld", n->ival);
    else if (n->kind == AST_FLOAT_LIT)
        fprintf(stderr, " 0x%08lx", n->uval);
    else if (n->sval != NULL)
        fprintf(stderr, " '%s'", n->sval);
    if (n->op != 0)
        fprintf(stderr, " op=%d", n->op);
    fputc('\n', stderr);

    ast_dump(n->a, depth + 1);
    ast_dump(n->b, depth + 1);
    ast_dump(n->c, depth + 1);
    ast_dump(n->d, depth + 1);
    for (i = 0; i < n->list_len; i++)
        ast_dump(n->list[i], depth + 1);
}

static int ast_has_unknown_member(const struct AstNode *n)
{
    int i;

    if (n == NULL)
        return 0;
    if ((n->kind == AST_MEMBER && ast_member_field_for_sizeof(n) == NULL) ||
        ast_has_unknown_member(n->a) || ast_has_unknown_member(n->b) ||
        ast_has_unknown_member(n->c) || ast_has_unknown_member(n->d))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (ast_has_unknown_member(n->list[i]))
            return 1;
    return 0;
}

/* The size of a sizeof operand in a constant expression: the lexer is on a
 * unary expression that is not a type name. The tree is only measured, so it
 * lives here and is dropped. */
int ast_parse_constant_sizeof(void)
{
    struct AstArena arena;
    struct AstNode *operand;
    int overlay = g_bind_overlay_on;
    int diagnostics = g_diag_error_count;
    int size = 0;

    ast_arena_init(&arena);
    /* The objects of a block still being built are not in the local table. */
    g_bind_overlay_on = 1;
    operand = p_unary(&arena);
    if (operand != NULL)
        ast_validate_expr_members(operand);
    if (g_diag_error_count == diagnostics) {
        if (ast_sizeof_whole_vla_sym(operand) != NULL)
            error_here("sizeof applied to a variable-length array is not supported");
        else if (operand == NULL || ast_has_unknown_member(operand))
            error_here("unsupported sizeof expression");
        else
            size = ast_sizeof_expr_value(operand);
    }
    g_bind_overlay_on = overlay;
    ast_arena_free(&arena);
    return size > 0 ? size : 2;
}
