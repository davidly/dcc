/**
 * @file dcc_types.c
 * @brief Implements the target type model and aggregate/type-name parsing.
 *
 * @par Role
 * Encodes size and pointer-depth operations, array dimensions and strides,
 * integer promotions and usual arithmetic conversions,
 * target-size checks, struct/union and bitfield layout, typedef and enum
 * lookup, qualifiers, base types, declarators, and abstract type names.
 *
 * @par Key entry points
 * type_size(), type_ptr_depth(), parse_base_type(), parse_type(),
 * parse_type_name_decl(), parse_struct_definition(), and find_field_def().
 *
 * @par Boundary
 * Function declarators are completed by dcc_expr.c and dcc_func.c; typed
 * constant evaluation lives in dcc_fold.c and dcc_constexpr.c. This module
 * defines types and emits no function-body code.
 */

#include "dcc.h"

int find_enum_const(const char *name)
{
    int i;
    /* Newest first, so an inner block's constant shadows an outer one. */
    for (i = nenum_consts - 1; i >= 0; --i)
        if (!strcmp(enum_const_names[i], name))
            return i;
    return -1;
}

int is_type_qualifier_token(int k)
{
    return k == TOK_CONST || k == TOK_VOLATILE;
}

int is_restrict_qualifier_token(void)
{
    /* `restrict` is a C99/C11 keyword but dcc's lexer has no dedicated token
     * for it, so it arrives as an identifier.  Treat it as a type qualifier
     * everywhere ordinary const/volatile qualifiers are accepted. */
    return g_lex.tok.kind == TOK_ID && !strcmp(g_lex.tok.text, "restrict");
}

void skip_parameter_array_qualifiers(void)
{
    while (is_type_qualifier_token(g_lex.tok.kind) || is_restrict_qualifier_token() ||
           g_lex.tok.kind == TOK_STATIC)
        next_token();
}

void skip_type_qualifiers(void)
{
    (void)skip_type_qualifiers_volatile();
}

int skip_type_qualifiers_volatile(void)
{
    int saw_volatile;

    saw_volatile = 0;
    while (is_type_qualifier_token(g_lex.tok.kind) || is_restrict_qualifier_token()) {
        if (g_lex.tok.kind == TOK_VOLATILE)
            saw_volatile = 1;
        next_token();
    }
    return saw_volatile;
}

int parse_type(void);
int is_unsupported_target_type_name(const char *name)
{
    return name && (!strcmp(name, "double") || !strcmp(name, "int64_t") || !strcmp(name, "uint64_t"));
}
int type_struct_id(int type)
{
    return (type / 256) & 255;
}

int make_struct_type(int id)
{
    return TYPE_STRUCT | (id * 256);
}

int type_size(int type)
{
    int sid;

    if (type & (TYPE_PTR | TYPE_PTR2)) return 2;
    if (type & TYPE_STRUCT) {
        sid = type_struct_id(type);
        if (sid > 0 && sid <= nstruct_defs)
            return struct_defs[sid - 1].size;
        return 0;
    }
    if ((type & 15) == TYPE_CHAR) return 1;
    if ((type & 15) == TYPE_BOOL) return 1;
    if ((type & 15) == TYPE_VOID) return 0;
    if ((type & 15) == TYPE_LONG) return 4;
    if ((type & 15) == TYPE_FLOAT) return 4;
    return 2;
}

int type_is_long(int type)
{
    if (type & (TYPE_PTR | TYPE_PTR2)) return 0;
    return (type & ~TYPE_UNSIGNED & 15) == TYPE_LONG;
}

int type_is_float(int type)
{
    if (type & (TYPE_PTR | TYPE_PTR2)) return 0;
    return (type & 15) == TYPE_FLOAT;
}

int type_is_bool(int type)
{
    if (type & (TYPE_PTR | TYPE_PTR2)) return 0;
    return (type & 15) == TYPE_BOOL;
}

/* Bytes of an array; those of one element if a bound is not known. */
int row_bytes(int type, const int *dims, int dim_count)
{
    int element = type_size(type) > 0 ? type_size(type) : 2;
    int bytes = element;
    int i;

    for (i = 0; i < dim_count; ++i)
        if (dims[i] <= 0 || !target_size_multiply(bytes, dims[i], &bytes))
            return element;
    return bytes;
}

/* Is a declarator of this type a pointer to the array of the typedef? Behind
 * two pointers or in an array the row has no place in a symbol. */
int typedef_row(const TypedefParseState *t, int type)
{
    return t->array_dim_count > 0 &&
           type_ptr_depth(type) == type_ptr_depth(t->base_type) + 1;
}

/* Completes g_ptr_array_* with the array of the typedef: `row *p`, `row (*p)[2]`. */
void append_typedef_row(const TypedefParseState *t)
{
    int i;

    for (i = 0; i < t->array_dim_count && g_ptr_array_dim_count < MAX_ARRAY_DIMS; ++i)
        g_ptr_array_dims[g_ptr_array_dim_count++] = t->array_dims[i];
    g_ptr_array_elem_size = row_bytes(t->base_type, g_ptr_array_dims, g_ptr_array_dim_count);
}

int object_array_size(int type, int count)
{
    int base_size;

    base_size = type_size(type);
    if (base_size <= 0)
        base_size = 2;

    return base_size * count;
}

int target_size_multiply(int left, int right, int *result)
{
    if (left < 0 || right < 0 || (right != 0 && left > 65535 / right)) {
        result[0] = 0;
        return 0;
    }

    result[0] = left * right;
    return 1;
}

/*
 * Number of scalar initializer "atoms" a single object of `type` consumes in a
 * brace initializer.  A scalar (or pointer) is one atom; a struct is the sum of
 * its fields' atoms (recursively); a union is the atoms of its first member
 * (only the first member is brace-initialized in C89).  Array fields multiply
 * by their element count.
 *
 * initializer_array_extent uses it as the number of atoms one struct element
 * of an omitted-dimension array occupies when braces are elided.
 */
int type_scalar_atom_count(int type)
{
    int sid;
    int i;
    int total;
    int is_union;

    if (type & (TYPE_PTR | TYPE_PTR2))
        return 1;
    if (!(type & TYPE_STRUCT))
        return 1;

    sid = type_struct_id(type);
    if (sid <= 0 || sid > nstruct_defs)
        return 1;
    is_union = struct_defs[sid - 1].is_union;

    total = 0;
    for (i = 0; i < nfield_defs; ++i) {
        struct FieldDef *fd;
        int fcount;
        int fatoms;
        int base;
        int d;

        fd = &field_defs[i];
        if (fd->parent_struct_id != sid || fd->is_promoted)
            continue;

        fcount = 1;
        if (fd->is_array) {
            if (fd->dim_count > 0) {
                fcount = 1;
                for (d = 0; d < fd->dim_count; ++d)
                    if (fd->dims[d] > 0)
                        fcount *= fd->dims[d];
            } else if (fd->array_len > 0) {
                fcount = fd->array_len;
            }
        }

        base = fd->is_array ? fd->elem_type : fd->type;
        fatoms = type_scalar_atom_count(base);
        if (fatoms <= 0)
            fatoms = 1;

        if (is_union) {
            total = fcount * fatoms;   /* only the first member is initialized */
            break;
        }
        total += fcount * fatoms;
    }

    if (total <= 0)
        total = 1;
    return total;
}

/*
 * Atoms the brace-enclosed initializer that starts at atom OFFSET of a struct
 * of `type` covers when the brace appears after brace-elided items: the whole
 * member or array element that starts there (or the one scalar when OFFSET
 * falls inside a scalar).  With `string_unit` nonzero the initializer is a
 * string literal of that basic type: it covers the innermost character array
 * that starts there, or one scalar (a pointer).  Counts the way
 * type_scalar_atom_count does.
 */
int type_brace_atoms_at(int type, int offset, int string_unit)
{
    int sid;
    int i;
    int start;
    int is_union;

    if ((type & (TYPE_PTR | TYPE_PTR2)) || !(type & TYPE_STRUCT))
        return 1;
    sid = type_struct_id(type);
    if (sid <= 0 || sid > nstruct_defs)
        return 1;
    is_union = struct_defs[sid - 1].is_union;

    start = 0;
    for (i = 0; i < nfield_defs; ++i) {
        struct FieldDef *fd = &field_defs[i];
        int dims[MAX_ARRAY_DIMS];
        int ndims = 0;
        int fcount = 1;
        int fatoms;
        int base;
        int span;
        int rel;
        int d;

        if (fd->parent_struct_id != sid || fd->is_promoted)
            continue;
        if (fd->is_array) {
            if (fd->dim_count > 0) {
                for (d = 0; d < fd->dim_count && d < MAX_ARRAY_DIMS; ++d)
                    dims[ndims++] = fd->dims[d] > 0 ? fd->dims[d] : 1;
            } else {
                dims[ndims++] = fd->array_len > 0 ? fd->array_len : 1;
            }
            for (d = 0; d < ndims; ++d)
                fcount *= dims[d];
        }
        base = fd->is_array ? fd->elem_type : fd->type;
        fatoms = type_scalar_atom_count(base);
        if (fatoms <= 0)
            fatoms = 1;
        span = fcount * fatoms;
        if (offset >= start + span) {
            if (is_union)
                break;
            start += span;
            continue;
        }
        rel = offset - start;
        if (string_unit != 0) {
            if ((base & TYPE_STRUCT) && type_ptr_depth(base) == 0)
                return type_brace_atoms_at(base, rel % fatoms, string_unit);
            return ndims > 0 && type_ptr_depth(base) == 0 &&
                   (base & 15) == string_unit &&
                   rel % dims[ndims - 1] == 0 ? dims[ndims - 1] : 1;
        }
        if (rel == 0)
            return span;
        for (d = 0; d < ndims; ++d) {
            span /= dims[d];
            if (rel % span == 0)
                return span;
        }
        return fatoms > 1 ? type_brace_atoms_at(base, rel % fatoms, 0) : 1;
    }
    return 1;
}

int type_ptr_depth(int type)
{
    if (type & TYPE_PTR2) return 2;
    if (type & TYPE_PTR) return 1;
    return 0;
}

int type_add_ptr(int type)
{
    if (type & TYPE_PTR)
        return type | TYPE_PTR2;
    return type | TYPE_PTR;
}

int type_decay_ptr(int type)
{
    if (type & TYPE_PTR2)
        return (type & ~TYPE_PTR2);
    if (type & TYPE_PTR)
        return (type & ~TYPE_PTR);
    return type;
}

int type_index_elem_size(int type)
{
    if (type & TYPE_PTR2) return 2;
    if (type & TYPE_PTR) {
        int base = type & 15;
        if (type & TYPE_STRUCT)
            return type_size(type & ~(TYPE_PTR | TYPE_PTR2));
        if (base == TYPE_BOOL) return 1;
        if (base == TYPE_CHAR) return 1;
        if (base == TYPE_VOID) return 1;
        if (base == TYPE_LONG) return 4;
        if (base == TYPE_FLOAT) return 4;
        return 2;
    }
    return type_size(type);
}


int sym_array_inner_count_from(struct Sym *s, int from_dim)
{
    int i;
    int n;

    n = 1;
    if (!s || s->dim_count <= 0)
        return 1;

    for (i = from_dim; i < s->dim_count; ++i) {
        if (s->dims[i] <= 0)
            return 1;
        n *= s->dims[i];
    }

    return n;
}

int sym_array_index_elem_size(struct Sym *s, int index_count)
{
    int elem;

    elem = type_size(s->type);
    if (elem <= 0)
        elem = 2;

    if (!s || s->dim_count <= 1)
        return s && s->elem_size > 0 ? s->elem_size : elem;

    return sym_array_inner_count_from(s, index_count + 1) * elem;
}

int sym_pointer_array_index_elem_size(struct Sym *s, int cur_type, int index_count)
{
    int elem;

    if (s && !s->is_array && s->dim_count > 0 && s->elem_size > 0) {
        if (index_count == 0)
            return s->elem_size;

        elem = type_size(type_decay_ptr(s->type));
        if (elem <= 0)
            elem = type_index_elem_size(cur_type);
        if (elem <= 0)
            elem = 2;

        if (index_count < s->dim_count)
            return sym_array_inner_count_from(s, index_count) * elem;
    }

    return type_index_elem_size(cur_type);
}

void infer_omitted_first_dim_from_init(struct Sym *s, int init_elems)
{
    int inner;

    if (!s || !s->is_array || s->dim_count <= 0 || s->dims[0] != 0)
        return;

    inner = sym_array_inner_count_from(s, 1);
    if (inner <= 0)
        inner = 1;

    s->dims[0] = (init_elems + inner - 1) / inner;
    s->array_len = s->dims[0];

    if (s->elem_size <= 0) {
        int elem = type_size(s->type);
        if (elem <= 0) elem = 2;
        s->elem_size = inner * elem;
    }
}


/* A struct or union object type whose member list has not been seen. */
int type_is_incomplete_struct(int type)
{
    int sid;

    if (!type_is_struct_object(type))
        return 0;
    sid = type_struct_id(type);
    return sid > 0 && sid <= nstruct_defs && !struct_defs[sid - 1].is_complete;
}

/* Reports a block-scope object declared with an incomplete struct type. */
void check_local_object_complete(const char *name, int type)
{
    char msg[160];

    if (scan_mode || g_decl.is_extern || !type_is_incomplete_struct(type))
        return;
    snprintf(msg, sizeof(msg), "variable '%s' has incomplete type 'struct %s'",
             name, struct_defs[type_struct_id(type) - 1].name);
    error_here(msg);
}

/* Tags a for-init declaration files, once its block-depth bias is dropped, sit
 * at a depth of their own so the loop can drop them (see exit_for_init_tags). */
#define FOR_TAG_DEPTH_BASE 0x4000

/* The innermost visible tag of that name wins. Entries are filed again when a
 * declaration is replayed, after the block-scope definitions bound by position
 * inside it were filed, so the newest entry is not always the innermost: a
 * for-init tag counts at the block depth of its loop, and loses a tie to a
 * tag of the loop body. Entries of one depth go to the newest. */
int find_struct_def(const char *name)
{
    int i, best = -1, best_depth = -1, best_rank = -1;

    for (i = 0; i < nstruct_defs; ++i) {
        int in_for = struct_defs[i].scope_depth >= FOR_TAG_DEPTH_BASE;
        int depth = in_for ? struct_defs[i].for_depth : struct_defs[i].scope_depth;
        int rank = !in_for;

        if (struct_defs[i].scope_depth < 0 ||
            strcmp(struct_defs[i].name, name) != 0)
            continue;
        if (depth > best_depth || (depth == best_depth && rank >= best_rank)) {
            best = i;
            best_depth = depth;
            best_rank = rank;
        }
    }

    return best + 1;
}

static int g_ast_tag_scope_bias;

/* Block depth tags are declared at: replay's scope depth, plus the blocks the
 * AST build has entered, whose declarations are not replayed yet. */
static int tag_scope_depth(void)
{
    return g_func_pass.scope_depth + g_ast_tag_scope_bias;
}

int current_tag_scope_depth(void)
{
    return tag_scope_depth();
}

/* Opens a block whose tag definitions the AST build binds ahead of replay. */
void enter_tag_scope(void)
{
    ++g_ast_tag_scope_bias;
}

/* Closes it: its tags leave scope, and replay binds them again by position. */
void leave_tag_scope(void)
{
    int i;

    for (i = nstruct_defs - 1; i >= 0; --i)
        if (struct_defs[i].scope_depth == tag_scope_depth())
            struct_defs[i].scope_depth = -1;
    --g_ast_tag_scope_bias;
}

/* Replay runs a for-init declaration at the enclosing block's depth. Filing
 * its tags one level deeper, then under a depth of their own, keeps them
 * visible through the loop body, nested blocks included, and lets the loop
 * drop them without hiding the enclosing block's tags. */

void enter_for_init_tags(void)
{
    ++g_ast_tag_scope_bias;
}

void exit_for_init_tags(int for_seq)
{
    int i;

    for (i = nstruct_defs - 1; i >= 0; --i)
        if (struct_defs[i].scope_depth == tag_scope_depth()) {
            struct_defs[i].scope_depth = FOR_TAG_DEPTH_BASE + for_seq;
            struct_defs[i].for_depth = tag_scope_depth();
        }
    --g_ast_tag_scope_bias;
}

void leave_for_tags(int for_seq)
{
    int i;

    for (i = nstruct_defs - 1; i >= 0; --i)
        if (struct_defs[i].scope_depth == FOR_TAG_DEPTH_BASE + for_seq)
            struct_defs[i].scope_depth = -1;
}

int add_struct_def(const char *name, int declares_tag, int anonymous)
{
    int id;
    int i;

    /* Frame scanning, AST support checks, and declaration replay revisit
     * the same local definition. Keep its type ID stable across those passes. */
    if (!anonymous && tag_scope_depth() > 0 && g_lex.tok.kind == '{') {
        for (i = nstruct_defs - 1; i >= 0; --i)
            if (struct_defs[i].definition_generation == g_src_generation &&
                struct_defs[i].definition_pos == g_lex.tok_start_pos) {
                int j;

                struct_defs[i].scope_depth = tag_scope_depth();
                /* The definition completes a mention of the tag made earlier
                 * in the same scope; those entries were filed again after
                 * this one, and would shadow it. */
                for (j = i + 1; j < nstruct_defs; ++j)
                    if (!struct_defs[j].is_complete &&
                        struct_defs[j].scope_depth == tag_scope_depth() &&
                        !strcmp(struct_defs[j].name, name))
                        struct_defs[j].scope_depth = -1;
                return i + 1;
            }
    }

    id = find_struct_def(name);
    if (id && (!declares_tag ||
               struct_defs[id - 1].scope_depth == tag_scope_depth()))
        return id;

    /* A later pass that mentions a tag before its definition means the entry
     * the first pass made there, which that definition completes. */
    if (!anonymous && tag_scope_depth() > 0)
        for (i = nstruct_defs - 1; i >= 0; --i)
            if (struct_defs[i].mention_generation == g_src_generation &&
                struct_defs[i].mention_pos == g_lex.tok_start_pos &&
                !strcmp(struct_defs[i].name, name)) {
                struct_defs[i].scope_depth = tag_scope_depth();
                return i + 1;
            }

    /* A local anonymous struct takes the spare entry while it is parsed again;
     * merge_local_anon_struct() then finds its first entry. */
    if (nstruct_defs >= MAX_STRUCTS - !(anonymous && tag_scope_depth() > 0))
        fatal("too many structs");

    id = ++nstruct_defs;
    memset(&struct_defs[id - 1], 0, sizeof(struct_defs[id - 1]));
    dcc_copy_str(struct_defs[id - 1].name, sizeof(struct_defs[id - 1].name), name);
    struct_defs[id - 1].first_field = nfield_defs;
    struct_defs[id - 1].scope_depth = anonymous ? 0 : tag_scope_depth();
    struct_defs[id - 1].mention_generation = g_src_generation;
    struct_defs[id - 1].mention_pos = g_lex.tok_start_pos;
    return id;
}

/* The body of tag SID was parsed again, because a bound in it named a local that
 * the earlier pass did not know. Its members from FRESH on replace those of the
 * earlier pass from OLD on: a lookup finds the first entry, and the members
 * after FRESH do not outlive a parse that only binds the declaration. */
static void replace_tag_fields(int sid, int old, int fresh)
{
    int first = old;
    int shared = 0;
    int i;

    for (i = fresh; i < nfield_defs; ++i) {
        if (field_defs[i].parent_struct_id != sid) {
            shared = 1; /* the body defines another tag */
            continue;
        }
        while (old < fresh && field_defs[old].parent_struct_id != sid)
            ++old;
        if (old == fresh || strcmp(field_defs[old].name, field_defs[i].name) != 0)
            return;
        field_defs[old++] = field_defs[i];
    }
    struct_defs[sid - 1].first_field = first;
    if (!shared)
        nfield_defs = fresh;
}

/* The operand of a sizeof in a constant expression; the lexer is after the
 * keyword. The expression may be a bound or a designator in a declaration, whose
 * own typedef and qualifier facts a type name in the operand must not replace. */
int parse_constant_sizeof(void)
{
    TypedefParseState typedef_state;
    DeclState decl = g_decl;
    int type;
    int size;

    typedef_parse_save(&typedef_state);
    if (g_lex.tok.kind == '(' && paren_starts_cast()) {
        next_token();
        size = sizeof_parse_type_operand(&type);
    } else {
        size = ast_parse_constant_sizeof();
    }
    typedef_parse_restore(&typedef_state);
    g_decl = decl;
    return size;
}

static void parse_tag_definition(int sid)
{
    struct StructDef *tag = &struct_defs[sid - 1];
    int diagnostics_before = g_diag_error_count;
    int old_field = tag->first_field;
    int fresh_field = nfield_defs;
    int again;
    TypedefParseState typedef_state;
    if (tag->is_complete && tag->scope_depth > 0 &&
        !tag->definition_had_errors &&
        tag->definition_generation == g_src_generation &&
        tag->definition_pos == g_lex.tok_start_pos) {
        LexState saved = lex_save();
        int depth = 0;
        do {
            /* A member declaration can introduce tags and enumerators in
             * the enclosing scope. Replay those bindings on every pass. */
            if (g_lex.tok.kind == TOK_ENUM || g_lex.tok.kind == TOK_STRUCT ||
                g_lex.tok.kind == TOK_UNION || g_lex.tok.kind == TOK_STATIC_ASSERT)
                break;
            if (g_lex.tok.kind == '{')
                ++depth;
            else if (g_lex.tok.kind == '}')
                --depth;
            next_token();
        } while (depth > 0 && g_lex.tok.kind != TOK_EOF);
        if (depth == 0)
            return;
        lex_restore(&saved);
    }
    again = tag->is_complete && tag->definition_generation == g_src_generation &&
            tag->definition_pos == g_lex.tok_start_pos;
    tag->definition_pos = g_lex.tok_start_pos;
    tag->definition_generation = g_src_generation;
    typedef_parse_save(&typedef_state);
    parse_struct_definition(sid);
    if (again)
        replace_tag_fields(sid, old_field, fresh_field);
    typedef_parse_restore(&typedef_state);
    tag->definition_had_errors = g_diag_error_count != diagnostics_before;
    tag->is_complete = 1;
}

/* Each parse of a declarator captures its prototype anew. */
static int funcptr_prototypes_same(const struct Sym *a, const struct Sym *b)
{
    for (; a != NULL && b != NULL; a = a->funcptr_result_prototype,
                                   b = b->funcptr_result_prototype) {
        int i;

        if (a == b)
            return 1;
        if (a->type != b->type || a->is_funcptr != b->is_funcptr ||
            a->pointee_volatile_mask != b->pointee_volatile_mask ||
            a->funcptr_return_type != b->funcptr_return_type ||
            a->has_proto != b->has_proto || a->proto_nargs != b->proto_nargs ||
            a->proto_variadic != b->proto_variadic)
            return 0;
        for (i = 0; i < MAX_PROTO_PARAMS; ++i)
            if (a->proto_types[i] != b->proto_types[i])
                return 0;
    }
    return a == b;
}

static int field_defs_same(const struct FieldDef *a, const struct FieldDef *b)
{
    int i;

    if (strcmp(a->name, b->name) != 0 || a->type != b->type ||
        !funcptr_prototypes_same(a->funcptr_prototype, b->funcptr_prototype) ||
        a->is_const != b->is_const || a->is_volatile != b->is_volatile ||
        a->pointee_volatile_mask != b->pointee_volatile_mask ||
        a->offset != b->offset || a->size != b->size ||
        a->is_array != b->is_array || a->array_len != b->array_len ||
        a->elem_type != b->elem_type || a->elem_size != b->elem_size ||
        a->dim_count != b->dim_count || a->is_anonymous != b->is_anonymous ||
        a->is_promoted != b->is_promoted || a->ctype != b->ctype || a->bit_width != b->bit_width ||
        a->bit_shift != b->bit_shift || a->bit_mask != b->bit_mask)
        return 0;
    for (i = 0; i < a->dim_count; ++i)
        if (a->dims[i] != b->dims[i])
            return 0;
    return 1;
}

/* Every pass over a function parses its local anonymous struct/union again
 * into a new entry (the parse and every diagnostic stay exactly as they
 * are).  When the entry just parsed is the last one in the table and has
 * the same members as the entry an earlier pass made for the same source
 * position, drop it and return the earlier entry, so one definition owns one
 * struct id and one set of fields.  Definitions that differ between passes
 * (a member width naming a block-local that only the later pass has
 * declared) keep their own entry, as does any body that registered another
 * struct or had errors.  The earlier entry takes the new __anon_N name so
 * diagnostics print the name each pass gives it. */
static int merge_local_anon_struct(int sid)
{
    struct StructDef *fresh = &struct_defs[sid - 1];
    int i;

    if (sid != nstruct_defs || !fresh->is_complete || fresh->definition_had_errors ||
        fresh->first_field < 0 || fresh->first_field > nfield_defs)
        return sid;
    for (i = fresh->first_field; i < nfield_defs; ++i)
        if (field_defs[i].parent_struct_id != sid)
            return sid;
    for (i = sid - 2; i >= 0; --i) {
        struct StructDef *old = &struct_defs[i];
        int j;
        int k;

        if (!old->local_anon || !old->is_complete || old->definition_had_errors ||
            old->definition_generation != fresh->definition_generation ||
            old->definition_pos != fresh->definition_pos ||
            old->size != fresh->size || old->is_union != fresh->is_union ||
            old->field_count != fresh->field_count ||
            old->scope_depth != fresh->scope_depth ||
            old->for_depth != fresh->for_depth)
            continue;
        k = fresh->first_field;
        for (j = 0; j < fresh->first_field && k < nfield_defs; ++j) {
            if (field_defs[j].parent_struct_id != i + 1)
                continue;
            if (!field_defs_same(&field_defs[j], &field_defs[k]))
                break;
            ++k;
        }
        if (k != nfield_defs)
            continue;
        for (; j < fresh->first_field; ++j)
            if (field_defs[j].parent_struct_id == i + 1)
                break;
        if (j < fresh->first_field)
            continue;
        dcc_copy_str(old->name, sizeof(old->name), fresh->name);
        nfield_defs = fresh->first_field;
        nstruct_defs = sid - 1;
        return i + 1;
    }
    return sid;
}

struct FieldDef *find_field_def(int struct_id, const char *field_name)
{
    int i;

    if (struct_id <= 0 || struct_id > nstruct_defs)
        return NULL;

    /* Search all fields by parent_struct_id — handles non-consecutive layout
     * caused by inline anonymous struct/union definitions whose fields are
     * interleaved in the flat field_defs[] array. */
    for (i = 0; i < nfield_defs; ++i) {
        if (field_defs[i].parent_struct_id == struct_id &&
            !strcmp(field_defs[i].name, field_name))
            return &field_defs[i];
    }

    return NULL;
}

static void promote_anonymous_aggregate_fields(int parent_struct_id, struct FieldDef *anon_fd)
{
    int child_sid;
    int i;
    int limit;

    if (anon_fd == NULL || !(anon_fd->type & TYPE_STRUCT) || type_ptr_depth(anon_fd->type) != 0)
        return;

    child_sid = type_struct_id(anon_fd->type);
    if (child_sid <= 0 || child_sid > nstruct_defs)
        return;

    limit = nfield_defs;
    for (i = 0; i < limit; ++i) {
        if (field_defs[i].parent_struct_id != child_sid || field_defs[i].is_anonymous)
            continue;
        if (field_defs[i].name[0] == 0)
            continue;
        if (nfield_defs >= MAX_FIELDS)
            fatal("too many struct fields");

        field_defs[nfield_defs] = field_defs[i];
        field_defs[nfield_defs].parent_struct_id = parent_struct_id;
        field_defs[nfield_defs].offset += anon_fd->offset;
        field_defs[nfield_defs].is_volatile |= anon_fd->is_volatile;
        field_defs[nfield_defs].is_anonymous = 0;
        field_defs[nfield_defs].is_promoted = 1;
        nfield_defs++;
    }
}

void parse_struct_definition(int struct_id)
{
    struct StructDef *sd;
    int ftype;
    char fname[64];
    int bytes;
    struct FieldDef field;
    int bit_next;
    int bit_unit_offset;
    int decl_type;
    int base_ctype;
    TypedefParseState base_typedef;
    int field_base_is_volatile;
    int field_base_pointee_is_volatile;
    unsigned int field_base_volatile_mask;

    sd = &struct_defs[struct_id - 1];

    expect('{');

    sd->first_field = nfield_defs;
    sd->field_count = 0;
    sd->size = 0;
    bit_next = 0;
    bit_unit_offset = 0;

    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}') {
        long member_start = g_lex.tok_start_pos;
        long member_generation = g_src_generation;

        /* C11 6.7.2.1: a static_assert-declaration is a valid struct-declaration.
         * It contributes no member and is consumed (through its ';') here. */
        if (g_lex.tok.kind == TOK_STATIC_ASSERT) {
            parse_static_assert_decl();
            continue;
        }
        /* Parse declaration specifiers only.  Pointer stars belong to each
         * individual member declarator: in `int *p, n, *q, a[2]`, applying
         * the first `*` to the shared declaration type incorrectly turns n
         * and a into pointer-valued fields. */
        decl_type = parse_base_type();
        base_ctype = g_base_ctype;
        typedef_parse_save(&base_typedef);
        field_base_is_volatile = g_decl.is_volatile;
        field_base_pointee_is_volatile = g_decl.pointee_is_volatile;
        field_base_volatile_mask = g_decl.pointee_volatile_mask;

        for (;;) {
            int is_funcptr_field;
            int is_anonymous_field;
            int is_unnamed_bitfield;
            int field_index;
            int ctype = ct_declarator_if_needed(base_ctype);
            int hidden;

            ftype = decl_type;
            /* The parameters or the bound of the last member replaced them. */
            typedef_parse_restore(&base_typedef);
            hidden = ct_hide_typedef_array(base_ctype, ctype);
            g_decl.is_volatile = field_base_is_volatile;
            g_decl.pointee_is_volatile = field_base_pointee_is_volatile;
            g_decl.pointee_volatile_mask = field_base_volatile_mask;
            while (accept('*')) {
                advance_pointer_qualifiers();
                ftype = type_add_ptr(ftype);
            }

            is_funcptr_field = 0;
            is_anonymous_field = 0;
            is_unnamed_bitfield = 0;
            if (parse_funcptr_declarator(&ftype, fname, sizeof(fname))) {
                is_funcptr_field = 1;
            } else {
                if (g_lex.tok.kind != TOK_ID) {
                    if (g_lex.tok.kind == ':' && (ftype & 15) == TYPE_INT &&
                        type_ptr_depth(ftype) == 0) {
                        fname[0] = 0;
                        is_unnamed_bitfield = 1;
                    } else if (g_lex.tok.kind == ';' && (ftype & TYPE_STRUCT) &&
                               type_ptr_depth(ftype) == 0) {
                        fname[0] = 0;
                        is_anonymous_field = 1;
                    } else {
                        error_here("field name expected");
                        break;
                    }
                } else {
                    dcc_copy_str(fname, sizeof(fname), g_lex.tok.text);
                    next_token();
                }
            }

            if (g_lex.tok.kind == ':') {
                int bw;
                next_token();
                bw = parse_typed_const_int_expr();
                if (bw < 0 || bw > 16) {
                    error_here("invalid bitfield width");
                    bw = 1;
                }

                if (nfield_defs >= MAX_FIELDS)
                    fatal("too many struct fields");

                /* First-pass C89 bitfields: pack into 16-bit int units.
                 * A zero-width field forces the next field into a new storage
                 * unit and allocates no field of its own (named or not).  It
                 * still terminates a declarator, so consume the trailing ','
                 * or leave the ';' for the caller.
                 */
                if (bw == 0) {
                    bit_next = 0;
                    if (!accept(',')) break;
                    continue;
                }
                if (bit_next == 0 || bit_next + bw > 16) {
                    bit_unit_offset = sd->is_union ? 0 : sd->size;
                    if (sd->is_union) {
                        if (sd->size < 2) sd->size = 2;
                    } else {
                        sd->size += 2;
                    }
                    bit_next = 0;
                }

                /* An unnamed bit-field reserves bits in the current unit but is
                 * not addressable and does not consume an initializer slot, so
                 * it gets no field_defs entry. */
                if (is_unnamed_bitfield) {
                    bit_next += bw;
                    if (!accept(',')) break;
                    continue;
                }

                memset(&field_defs[nfield_defs], 0, sizeof(field_defs[nfield_defs]));
                dcc_copy_str(field_defs[nfield_defs].name, sizeof(field_defs[nfield_defs].name), fname);
                if (((ftype & 15) != TYPE_INT && (ftype & 15) != TYPE_BOOL) ||
                    type_ptr_depth(ftype) != 0)
                    error_here("bitfield type must be int or unsigned int");
                if ((ftype & 15) == TYPE_BOOL && bw > 1)
                    error_here("_Bool bitfield width exceeds one bit");
                if ((ftype & 15) == TYPE_BOOL)
                    field_defs[nfield_defs].type = TYPE_BOOL;
                else
                    field_defs[nfield_defs].type =
                        ((ftype & TYPE_UNSIGNED) || g_parse_type_was_enum) ?
                        (TYPE_UNSIGNED | TYPE_INT) : TYPE_INT;
                field_defs[nfield_defs].is_volatile = g_decl.is_volatile;
                field_defs[nfield_defs].parent_struct_id = struct_id;
                field_defs[nfield_defs].offset = bit_unit_offset;
                field_defs[nfield_defs].elem_type = TYPE_UNSIGNED | TYPE_INT;
                field_defs[nfield_defs].elem_size = 2;
                field_defs[nfield_defs].size = 2;
                field_defs[nfield_defs].bit_width = bw;
                field_defs[nfield_defs].bit_shift = bit_next;
                field_defs[nfield_defs].bit_mask = (unsigned int)(((1UL << bw) - 1UL) << bit_next);
                nfield_defs++;
                sd->field_count++;
                bit_next += bw;

                if (!accept(',')) break;
                continue;
            }

            bit_next = 0;
            bytes = type_size(ftype);

            /* Filled in a local: an array bound may define a struct of its own,
             * whose members take the next slots. */
            memset(&field, 0, sizeof(field));
            dcc_copy_str(field.name, sizeof(field.name), fname);
            field.type = ftype;
            field.funcptr_prototype = capture_funcptr_prototype(ftype, is_funcptr_field);
            field.is_const = g_decl.is_const || g_decl.bank_typedef_const;
            field.is_volatile = g_decl.is_volatile;
            field.pointee_volatile_mask =
                g_decl.pointee_volatile_mask |
                (unsigned int)(g_decl.pointee_is_volatile != 0);
            field.parent_struct_id = struct_id;
            /* union: all fields at offset 0; struct: cumulative */
            field.offset = sd->is_union ? 0 : sd->size;

            field.elem_type = ftype;
            field.elem_size = bytes;

            if (is_funcptr_field && g_funcptr_decl_array_len > 0) {
                field.is_array = 1;
                field.array_len = g_funcptr_decl_array_len;
                field.dims[0] = g_funcptr_decl_array_len;
                field.dim_count = 1;
                bytes *= g_funcptr_decl_array_len;
            }

            while (accept('[')) {
                int flen;
                flen = parse_typed_array_bound_expr();
                expect(']');
                field.is_array = 1;
                if (field.array_len == 0)
                    field.array_len = flen;
                if (field.dim_count < MAX_ARRAY_DIMS)
                    field.dims[field.dim_count++] = flen;
                if (!target_size_multiply(bytes, flen, &bytes))
                    error_here("object size exceeds 16-bit address space");
            }

            /* An array typedef is the member's own element type: its
             * dimensions follow the declarator's, as in `T m[N][M]`. */
            if (base_typedef.array_dim_count > 0 && !is_funcptr_field && !hidden &&
                type_ptr_depth(ftype) == type_ptr_depth(base_typedef.base_type)) {
                int ti;

                for (ti = 0; ti < base_typedef.array_dim_count; ++ti) {
                    field.is_array = 1;
                    if (field.array_len == 0)
                        field.array_len = base_typedef.array_dims[ti];
                    if (field.dim_count < MAX_ARRAY_DIMS)
                        field.dims[field.dim_count++] =
                            base_typedef.array_dims[ti];
                    if (!target_size_multiply(bytes, base_typedef.array_dims[ti], &bytes))
                        error_here("object size exceeds 16-bit address space");
                }
            }

            field.ctype = ct_is_kept(ctype) ? ctype : 0;

            if (ct_audit_enabled())
                ct_audit("member", fname, ctype, ftype, field.dims, field.dim_count);
            field.size = bytes;
            field.is_anonymous = is_anonymous_field;
            if (nfield_defs >= MAX_FIELDS)
                fatal("too many struct fields");
            field_defs[nfield_defs] = field;
            field_index = nfield_defs;
            nfield_defs++;

            sd->field_count++;
            /* union: size = max(field_sizes); struct: cumulative sum */
            if (sd->is_union) {
                if (bytes > sd->size) sd->size = bytes;
            } else {
                if (bytes > 65535 - sd->size) {
                    error_here("object size exceeds 16-bit address space");
                    sd->size = 0;
                } else {
                    sd->size += bytes;
                }
            }

            if (is_anonymous_field)
                promote_anonymous_aggregate_fields(struct_id, &field_defs[field_index]);

            if (!accept(',')) break;
        }

        expect(';');
        /* A member that consumed nothing (`raw32_t ] u;`) would loop forever. */
        if (g_lex.tok_start_pos == member_start && g_src_generation == member_generation)
            next_token();
    }

    expect('}');
}


static int typedef_scope_base;
/* Where each enum constant was declared, to compare with typedefs[].pos. */
static long enum_const_pos[MAX_ENUM_CONSTS];
static long enum_const_gen[MAX_ENUM_CONSTS];

int enter_typedef_scope(void)
{
    int previous_base = typedef_scope_base;
    typedef_scope_base = ntypedefs;
    return previous_base;
}

void leave_typedef_scope(int previous_base)
{
    ntypedefs = typedef_scope_base;
    typedef_scope_base = previous_base;
}

int find_typedef(const char *name)
{
    int i;

    for (i = ntypedefs - 1; i >= 0; --i)
        if (!strcmp(typedefs[i].name, name)) return i;

    return -1;
}

/* An object named like a typedef may hide it from now on (`name#suffix` is an
 * object's internal name). */
void note_typedef_hider(const char *name)
{
    size_t length = strcspn(name, "#");
    int i;

    for (i = ntypedefs - 1; i >= 0; --i)
        if (!strncmp(typedefs[i].name, name, length) && typedefs[i].name[length] == 0) {
            typedefs[i].maybe_hidden = 1;
            return;
        }
}

/* The typedef a name denotes here, or -1 when it is none or a later object
 * declaration or enumerator in scope, live or in a block still being built,
 * hides it. */
int find_type_name(const char *name)
{
    int i = find_typedef(name);
    int constant;
    const struct Sym *local;
    long pos;

    if (i < 0 || !typedefs[i].maybe_hidden)
        return i;
    pos = typedefs[i].gen == g_src_generation ? typedefs[i].pos : -1;
    constant = find_enum_const(name);
    if (constant >= 0 && enum_const_gen[constant] == g_src_generation &&
        enum_const_pos[constant] > pos)
        return -1;
    local = find_local(name);
    return (local != NULL && local->s3p1_pos > pos) || ast_block_decl_pos(name) > pos ? -1 : i;
}

void add_typedef_name_ex(const char *name, int type, int array_len, int is_func,
                         int is_volatile, int pointee_is_volatile)
{
    int i;
    int pi;

    note_local_name_declared(name);
    i = find_typedef(name);
    if (i < typedef_scope_base) {
        if (ntypedefs >= MAX_TYPEDEFS) fatal("too many typedefs");
        i = ntypedefs++;
        memset(&typedefs[i], 0, sizeof(typedefs[i]));
        strncpy(typedefs[i].name, name, sizeof(typedefs[i].name) - 1);
    }

    typedefs[i].pos = g_lex.tok_start_pos;
    typedefs[i].gen = g_src_generation;
    typedefs[i].type = type;
    typedefs[i].is_volatile = is_volatile;
    typedefs[i].pointee_is_volatile = pointee_is_volatile;
    typedefs[i].pointee_volatile_mask = (unsigned int)(pointee_is_volatile != 0);
    typedefs[i].array_len = array_len;
    typedefs[i].array_base_type = type;
    typedefs[i].is_func = is_func;
    typedefs[i].has_proto = g_funcptr_has_proto;
    typedefs[i].funcptr_return_type = g_funcptr_return_type;
    typedefs[i].funcptr_result_prototype = g_funcptr_result_prototype;
    typedefs[i].proto_nargs = g_funcptr_proto_nargs;
    typedefs[i].proto_variadic = g_funcptr_proto_variadic;
    for (pi = 0; pi < MAX_PROTO_PARAMS; ++pi)
        typedefs[i].proto_types[pi] = g_funcptr_proto_types[pi];
    if (g_funcptr_return_type == 0 && g_typedef_funcptr_return_type != 0) {
        typedefs[i].funcptr_return_type = g_typedef_funcptr_return_type;
        typedefs[i].funcptr_result_prototype = g_typedef_funcptr_result_prototype;
        typedefs[i].has_proto = g_typedef_has_proto;
        typedefs[i].proto_nargs = g_typedef_proto_nargs;
        typedefs[i].proto_variadic = g_typedef_proto_variadic;
        memcpy(typedefs[i].proto_types, g_typedef_proto_types, sizeof(g_typedef_proto_types));
    }
}

void add_typedef_name(const char *name, int type, int array_len)
{
    add_typedef_name_ex(name, type, array_len, 0, 0, 0);
}

int g_base_type_calls;
int g_base_ctype;

int parse_base_type(void)
{
    int t;
    int ctype = 0;
    int td;
    int saw_any;
    int saw_unsigned;
    int saw_long;
    int saw_long_long;
    int saw_short;
    int saw_int;
    int saw_char;
    int saw_void;
    int saw_float;
    int saw_bool;
    int saw_signed;
    int saw_tag;
    int storage_class_seen;

    g_base_type_calls++;
    t = 0;
    saw_any = 0;
    saw_unsigned = 0;
    saw_long = 0;
    saw_long_long = 0;
    saw_short = 0;
    saw_int = 0;
    saw_char = 0;
    saw_void = 0;
    saw_float = 0;
    saw_bool = 0;
    saw_signed = 0;
    saw_tag = 0;
    storage_class_seen = 0;
    g_typedef_array_len = 0;
    g_typedef_array_dim_count = 0;
    memset(g_typedef_array_dims, 0, sizeof(g_typedef_array_dims));
    g_typedef_base_type = 0;
    g_typedef_is_func = 0;
    g_typedef_has_proto = 0;
    g_typedef_funcptr_return_type = 0;
    g_typedef_funcptr_result_prototype = NULL;
    g_typedef_proto_nargs = 0;
    g_typedef_proto_variadic = 0;
    memset(g_typedef_proto_types, 0, sizeof(g_typedef_proto_types));
    g_decl.is_register = 0;
    g_decl.is_const = 0;
    g_decl.bank_typedef_const = 0;
    g_decl.is_volatile = 0;
    g_decl.pointee_is_volatile = 0;
    g_decl.pointee_volatile_mask = 0;
    g_decl.is_inline = 0;
    g_decl.is_noreturn = 0;
    g_decl.is_fastcall = 0;
    g_parse_type_was_enum = 0;

    /* C89 declaration specifiers are order-independent. */
    for (;;) {
        if (g_lex.tok.kind == TOK_REGISTER) {
            if (storage_class_seen)
                error_here("multiple storage classes in declaration");
            storage_class_seen = 1;
            g_decl.is_register = 1;
            next_token();
            continue;
        }
        if (g_lex.tok.kind == TOK_CONST) { g_decl.is_const = 1; next_token(); continue; }
        if (g_lex.tok.kind == TOK_INLINE) { g_decl.is_inline = 1; next_token(); continue; }
        if (g_lex.tok.kind == TOK_NORETURN) { g_decl.is_noreturn = 1; next_token(); continue; }
        if (g_lex.tok.kind == TOK_VOLATILE ||
            g_lex.tok.kind == TOK_AUTO) {
            if (g_lex.tok.kind == TOK_VOLATILE) {
                g_decl.is_volatile = 1;
            } else if (g_lex.tok.kind == TOK_AUTO) {
                if (storage_class_seen)
                    error_here("multiple storage classes in declaration");
                storage_class_seen = 1;
            }
            next_token();
            continue;
        }
        if (g_lex.tok.kind == TOK_EXTERN) {
            if (storage_class_seen)
                error_here("multiple storage classes in declaration");
            storage_class_seen = 1;
            g_decl.is_extern = 1;
            next_token();
            continue;
        }
        if (g_lex.tok.kind == TOK_STATIC) {
            if (storage_class_seen)
                error_here("multiple storage classes in declaration");
            storage_class_seen = 1;
            g_decl.is_static = 1;
            next_token();
            continue;
        }
        /* A struct, union or enum specifier stands alone: `int struct S`
         * and `struct S long` are errors. */
        if (saw_tag &&
            (g_lex.tok.kind == TOK_UNSIGNED || g_lex.tok.kind == TOK_SIGNED ||
             g_lex.tok.kind == TOK_LONG || g_lex.tok.kind == TOK_SHORT ||
             g_lex.tok.kind == TOK_INT || g_lex.tok.kind == TOK_FLOAT ||
             g_lex.tok.kind == TOK_BOOL || g_lex.tok.kind == TOK_CHAR ||
             g_lex.tok.kind == TOK_VOID))
            error_here("conflicting type specifiers");
        if ((g_lex.tok.kind == TOK_STRUCT || g_lex.tok.kind == TOK_UNION ||
             g_lex.tok.kind == TOK_ENUM) &&
            (saw_tag || saw_unsigned || saw_signed || saw_long || saw_short ||
             saw_int || saw_float || saw_bool || saw_char || saw_void))
            error_here("conflicting type specifiers");
        if (g_lex.tok.kind == TOK_UNSIGNED) { saw_unsigned = 1; saw_any = 1; next_token(); continue; }
        if (g_lex.tok.kind == TOK_SIGNED) { saw_signed = 1; saw_any = 1; next_token(); continue; }
        if (g_lex.tok.kind == TOK_LONG) {
            if (saw_long && !saw_long_long) {
                error_here("long long is not supported by dcc's CP/M/Z80 target; use long");
                saw_long_long = 1;
            }
            saw_long = 1;
            saw_any = 1;
            next_token();
            continue;
        }
        /* One of int, float, _Bool, char and void, and short at most once:
         * `float float b` and `int char c` are errors. */
        if (g_lex.tok.kind == TOK_SHORT || g_lex.tok.kind == TOK_INT ||
            g_lex.tok.kind == TOK_FLOAT || g_lex.tok.kind == TOK_BOOL ||
            g_lex.tok.kind == TOK_CHAR || g_lex.tok.kind == TOK_VOID) {
            int kind = g_lex.tok.kind;

            if ((kind == TOK_SHORT && saw_short) ||
                (kind != TOK_SHORT &&
                 saw_int + saw_float + saw_bool + saw_char + saw_void > 0))
                error_here("conflicting type specifiers");
            if (kind == TOK_SHORT) saw_short = 1;
            if (kind == TOK_INT) saw_int = 1;
            if (kind == TOK_FLOAT) saw_float = 1;
            if (kind == TOK_BOOL) saw_bool = 1;
            if (kind == TOK_CHAR) saw_char = 1;
            if (kind == TOK_VOID) saw_void = 1;
            saw_any = 1;
            next_token();
            continue;
        }

        if (g_lex.tok.kind == TOK_STRUCT || g_lex.tok.kind == TOK_UNION) {
            int sid;
            int struct_is_volatile;
            int struct_pointee_is_volatile;
            unsigned int struct_volatile_mask;
            char sname[64];
            int is_union_kw;
            struct_is_volatile = g_decl.is_volatile;
            struct_pointee_is_volatile = g_decl.pointee_is_volatile;
            struct_volatile_mask = g_decl.pointee_volatile_mask;
            is_union_kw = (g_lex.tok.kind == TOK_UNION);
            next_token();
            if (g_lex.tok.kind == TOK_ID) {
                long tag_pos = g_lex.tok_start_pos;

                dcc_copy_str(sname, sizeof(sname), g_lex.tok.text);
                next_token();
                if (g_lex.tok.kind == '{' || g_lex.tok.kind == ';')
                    s3p1_tag(sname, tag_pos);
                if (g_bind_tag_skip && g_lex.tok.kind == '{') {
                    /* The bind of a span whose tags the tags pass registered:
                     * the registered entry stands for the body, which is
                     * skipped and changes no table. */
                    sid = ast_bind_skip_struct_body(sname, is_union_kw);
                    g_decl.is_volatile = struct_is_volatile;
                    g_decl.pointee_is_volatile = struct_pointee_is_volatile;
                    g_decl.pointee_volatile_mask = struct_volatile_mask;
                    t = sid > 0 ? make_struct_type(sid) : TYPE_INT;
                    saw_any = 1;
                    saw_tag = 1;
                    continue;
                }
                sid = add_struct_def(sname, g_lex.tok.kind == '{' ||
                                            g_lex.tok.kind == ';', 0);
            } else if (g_lex.tok.kind == '{') {
                s3p1_tag("", g_lex.tok_start_pos);
                if (g_bind_tag_skip) {
                    sid = ast_bind_skip_struct_body(NULL, is_union_kw);
                    g_decl.is_volatile = struct_is_volatile;
                    g_decl.pointee_is_volatile = struct_pointee_is_volatile;
                    g_decl.pointee_volatile_mask = struct_volatile_mask;
                    t = sid > 0 ? make_struct_type(sid) : TYPE_INT;
                    saw_any = 1;
                    saw_tag = 1;
                    continue;
                }
                sprintf(sname, "__anon_%d", ++g_anon_struct_counter);
                sid = add_struct_def(sname, 1, 1);
                struct_defs[sid - 1].local_anon = tag_scope_depth() > 0;
            } else {
                error_here("struct/union name or '{' expected");
                sprintf(sname, "__anon_%d", ++g_anon_struct_counter);
                sid = add_struct_def(sname, 1, 1);
            }
            if (is_union_kw) struct_defs[sid - 1].is_union = 1;
            if (g_lex.tok.kind == '{') {
                parse_tag_definition(sid);
                if (struct_defs[sid - 1].local_anon)
                    sid = merge_local_anon_struct(sid);
                if (sid >= MAX_STRUCTS)
                    fatal("too many structs");
                g_decl.is_volatile = struct_is_volatile;
                g_decl.pointee_is_volatile = struct_pointee_is_volatile;
                g_decl.pointee_volatile_mask = struct_volatile_mask;
            }
            t = make_struct_type(sid);
            saw_any = 1;
            saw_tag = 1;
            /* Declaration specifiers are order-independent.  Keep scanning so
             * standard forms such as `struct S static object` and
             * `struct S const object` accept storage classes and qualifiers
             * written after the aggregate type specifier. */
            continue;
        }

        if (g_lex.tok.kind == TOK_ENUM) {
            int cur_val;
            cur_val = 0;
            next_token();
            if (g_lex.tok.kind == TOK_ID) {
                long tag_pos = g_lex.tok_start_pos;
                char etag[64];

                dcc_copy_str(etag, sizeof(etag), g_lex.tok.text);
                next_token();
                if (g_lex.tok.kind == '{')
                    s3p1_tag(etag, tag_pos);
            }
            if (g_lex.tok.kind == '{' && g_bind_tag_skip) {
                (void)ast_bind_skip_enum_body();
            } else if (g_lex.tok.kind == '{') {
                next_token();
                while (g_lex.tok.kind != '}' && g_lex.tok.kind != TOK_EOF) {
                    char ename[64];
                    int ei;
                    int dup;
                    long epos;
                    if (g_lex.tok.kind != TOK_ID) {
                        error_here("enum constant name expected");
                        while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}')
                            next_token();
                        break;
                    }
                    epos = g_lex.tok_start_pos;
                    dcc_copy_str(ename, sizeof(ename), g_lex.tok.text);
                    next_token();

                    /* C89 enumerator values are integer constant expressions,
                     * not just bare numeric literals.  This accepts forms such
                     * as B = A + 2, C = (1 << 4), D = sizeof(int), and
                     * negative expressions. */
                    if (accept('=')) {
                        cur_val = parse_enum_const_value();
                        if (g_lex.tok.kind != ',' && g_lex.tok.kind != '}') {
                            while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '}')
                                next_token();
                        }
                    }

                    if (cur_val < -32768 || cur_val > 32767) {
                        error_here("enumerator value is not representable as 16-bit int");
                        cur_val = 0;
                    }

                    dup = 0;
                    for (ei = enum_scope_base; ei < nenum_consts; ++ei) {
                        if (!strcmp(enum_const_names[ei], ename)) {
                            error_here("duplicate enum constant");
                            dup = 1;
                            break;
                        }
                    }
                    if (!dup && nenum_consts < MAX_ENUM_CONSTS) {
                        note_local_name_declared(ename);
                        dcc_copy_str(enum_const_names[nenum_consts], sizeof(enum_const_names[nenum_consts]), ename);
                        enum_const_values[nenum_consts] = cur_val;
                        enum_const_pos[nenum_consts] = epos;
                        enum_const_gen[nenum_consts] = g_src_generation;
                        note_typedef_hider(ename);
                        ast_note_enum_const(nenum_consts);
                        nenum_consts++;
                        s3p1_enum(ename, epos);
                    }
                    cur_val++;
                    if (!accept(',')) break;
                    /* Be liberal for common code that leaves a trailing comma
                     * before the closing brace. */
                    if (g_lex.tok.kind == '}') break;
                }
                expect('}');
            }
            t = TYPE_INT;
            g_parse_type_was_enum = 1;
            saw_any = 1;
            saw_tag = 1;
            break;
        }

        if (!saw_any && g_lex.tok.kind == TOK_ID && !strcmp(g_lex.tok.text, "double")) {
            error_here("double is not supported by dcc's CP/M/Z80 target; use float");
            saw_float = 1;
            saw_any = 1;
            next_token();
            continue;
        }

        if (!saw_any && g_lex.tok.kind == TOK_ID &&
            (!strcmp(g_lex.tok.text, "int64_t") || !strcmp(g_lex.tok.text, "uint64_t"))) {
            error_here("64-bit integer types are not supported by dcc's CP/M/Z80 target; use long");
            saw_long = 1;
            saw_any = 1;
            next_token();
            continue;
        }

        if (!saw_any && g_lex.tok.kind == TOK_ID && (td = find_type_name(g_lex.tok.text)) >= 0) {
            t = typedefs[td].type;
            ctype = typedefs[td].ctype;
            g_typedef_base_type = typedefs[td].array_base_type;
            g_decl.bank_typedef_const = typedefs[td].bank_is_const;
            g_decl.is_volatile |= typedefs[td].is_volatile;
            g_decl.pointee_is_volatile = typedefs[td].pointee_is_volatile;
            g_decl.pointee_volatile_mask = typedefs[td].pointee_volatile_mask;
            g_typedef_array_len = typedefs[td].array_len;
            g_typedef_array_dim_count = typedefs[td].dim_count;
            memcpy(g_typedef_array_dims, typedefs[td].dims,
                   sizeof(g_typedef_array_dims));
            g_typedef_is_func = typedefs[td].is_func;
                 g_typedef_has_proto = typedefs[td].has_proto;
                 g_typedef_funcptr_return_type = typedefs[td].funcptr_return_type;
                 g_typedef_funcptr_result_prototype = typedefs[td].funcptr_result_prototype;
                 g_typedef_proto_nargs = typedefs[td].proto_nargs;
                 g_typedef_proto_variadic = typedefs[td].proto_variadic;
                 memcpy(g_typedef_proto_types, typedefs[td].proto_types,
                     sizeof(g_typedef_proto_types));
            saw_any = 1;
            next_token();
            break;
        }
        break;
    }

    if (!saw_any) {
        if (storage_class_seen) {
            t = TYPE_INT;
        } else {
            error_here("type expected");
            t = TYPE_INT;
        }
    } else if (t == 0) {
        /* void and _Bool take no modifier, float no short, signed or
         * unsigned, and char no short or long; short and long, and signed
         * and unsigned, exclude each other. dcc accepted `unsigned void *p`
         * and `void short *p`, and `*p = 5` then stopped with "MIR emission
         * is required" (syntax-crash-fuzz seed 3200406). */
        if (((saw_void || saw_bool) &&
             (saw_short || saw_long || saw_signed || saw_unsigned)) ||
            (saw_float && (saw_short || saw_signed || saw_unsigned)) ||
            (saw_char && (saw_short || saw_long)) ||
            (saw_short && saw_long) || (saw_signed && saw_unsigned))
            error_here("conflicting type specifiers");
        if (saw_bool) t = TYPE_BOOL;
        else if (saw_float) t = TYPE_FLOAT;
        else if (saw_void) t = TYPE_VOID;
        else if (saw_char) t = TYPE_CHAR;
        else if (saw_long) t = TYPE_LONG;
        else t = TYPE_INT;
        (void)saw_short;
        if (saw_unsigned && t != TYPE_FLOAT && t != TYPE_VOID)
            t |= TYPE_UNSIGNED;
    }
    if (skip_type_qualifiers_volatile())
        g_decl.is_volatile = 1;
    g_base_ctype = ctype != 0 ? ctype : ct_from_code(t);
    return t;
}

void advance_pointer_qualifiers(void)
{
    g_decl.pointee_volatile_mask =
        ((g_decl.pointee_volatile_mask |
          (unsigned int)(g_decl.pointee_is_volatile != 0)) << 1) |
        (unsigned int)(g_decl.is_volatile != 0);
    g_decl.pointee_is_volatile = g_decl.is_volatile;
    g_decl.is_volatile = skip_type_qualifiers_volatile();
}

int parse_type(void)
{
    int t;
    t = parse_base_type();
    while (accept('*')) {
        advance_pointer_qualifiers();
        t = type_add_ptr(t);
        g_base_ctype = ct_pointer(g_base_ctype);
    }
    return t;
}

void skip_type_name_param_list(void)
{
    int depth;

    depth = 1;
    next_token();
    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == '(')
            depth++;
        else if (g_lex.tok.kind == ')')
            depth--;
        next_token();
    }
}

/* The type name that parse_type_name_dimensions() read last is `T (**)[N]`. */
int g_type_name_row;

/* A type name after its base type `t`. */
static int parse_type_name_declarator(int t, int *typep, int *sizep, int *dims)
{
    int sz;
    int n;
    int saw_paren_ptr;
    int size_is_pointer_object;
    int return_type;
    int dim_count = 0;
    int open_dim;
    int row = 0;
    int stars;
    struct Sym *result_prototype;

    g_type_name_row = 0;
    g_funcptr_return_type = 0;
    g_funcptr_result_prototype = NULL;
    saw_paren_ptr = 0;
    size_is_pointer_object = 0;
    sz = type_size(t);
    if (g_typedef_array_len > 0)
        sz = object_array_size(t, g_typedef_array_len);
    if (dims != NULL && g_typedef_array_len > 0 && g_lex.tok.kind != '*') {
        dim_count = g_typedef_array_dim_count;
        memcpy(dims, g_typedef_array_dims, dim_count * sizeof(*dims));
    }
    if (sz <= 0)
        sz = 1;

    stars = type_ptr_depth(t);
    while (accept('*')) {
        advance_pointer_qualifiers();
        t = type_add_ptr(t);
        ++stars;
        sz = 2;
    }

    return_type = t;
    result_prototype = capture_funcptr_prototype(t, 0);
    if (g_lex.tok.kind == '(' && parse_abstract_funcptr_declarator(&t)) {
        typep[0] = t;
        sizep[0] = 2;
        return 0;
    }
    if (g_lex.tok.kind == '(') {
        next_token();
        skip_type_qualifiers();
        saw_paren_ptr = 0;
        while (accept('*')) {
            advance_pointer_qualifiers();
            ++saw_paren_ptr;
        }
        if (g_lex.tok.kind == TOK_ID)
            next_token();
        if (g_lex.tok.kind == ')') {
            next_token();
            if (saw_paren_ptr) {
                for (n = 0; n < saw_paren_ptr; ++n)
                    t = type_add_ptr(t);
                sz = 2;
                size_is_pointer_object = 1;
            }
        } else {
            while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != ')')
                next_token();
            if (g_lex.tok.kind == ')')
                next_token();
            if (saw_paren_ptr) {
                for (n = 0; n < saw_paren_ptr; ++n)
                    t = type_add_ptr(t);
                sz = 2;
                size_is_pointer_object = 1;
            }
        }
    } else if (g_lex.tok.kind == TOK_ID) {
        /* Also accept the same helper for declarations with a concrete name.
         * sizeof(type) normally uses an abstract declarator, but accepting an
         * identifier here lets the cast parser reuse the helper for old DCC
         * function-pointer forms without changing ordinary expression parsing.
         */
        next_token();
    }

    for (;;) {
        if (g_lex.tok.kind == '[') {
            next_token();
            n = 0;
            open_dim = 0;
            if (g_lex.tok.kind != ']')
                n = parse_typed_array_bound_expr();
            else if (dims != NULL && dim_count == 0 && !size_is_pointer_object)
                open_dim = 1;
            expect(']');
            if (n < 0)
                n = 0;
            if (n == 0)
                n = 1;
            /* `(T[]){ ... }`: the extent comes from the initializer, see
             * compound_literal_open_dimension. */
            if (open_dim) {
                dims[dim_count++] = 0;
                continue;
            }
            /* In an abstract declarator such as char (*)[4], the [4]
             * qualifies the pointee, not the object being sized.  Keep the
             * result pointer-sized.  Without this, sizeof(char (*)[4]) was
             * incorrectly computed as 2 * 4.
             */
            if (!size_is_pointer_object) {
                sz *= n;
                if (dims != NULL && dim_count < MAX_ARRAY_DIMS)
                    dims[dim_count++] = n;
            } else
                row = 1;
        } else if (g_lex.tok.kind == '(') {
            /* Function type suffix.  Function designators are pointer-sized
             * only when the declarator already introduced a pointer, e.g.
             *     sizeof(int (*)(int))
             * Plain sizeof(function type) is invalid C; keep a small, safe
             * size so DCC can continue after the diagnostic-free parse.
             */
            if (saw_paren_ptr) {
                DeclState saved_decl = g_decl;
                next_token();
                parse_funcptr_prototype_suffix();
                g_decl = saved_decl;
                g_funcptr_return_type = return_type;
                g_funcptr_result_prototype = result_prototype;
            } else {
                skip_type_name_param_list();
            }
            if (t & (TYPE_PTR | TYPE_PTR2))
                sz = 2;
            else if (sz <= 0)
                sz = 1;
        } else {
            break;
        }
    }

    /* the type code of `T ***` has no place for the third level either */
    g_type_name_row = row || stars + saw_paren_ptr > 2;
    typep[0] = t;
    sizep[0] = sz;
    return dim_count;
}

int parse_type_name_dimensions(int *typep, int *sizep, int *dims)
{
    return parse_type_name_declarator(parse_base_type(), typep, sizep, dims);
}

/* The same for the operand of a sizeof. The type table knows the size of a
 * grouped declarator, `T (*[3])[7]`, that the older fields do not hold. */
int parse_sizeof_type_name(int *typep, int *sizep, int *dims)
{
    int type = parse_base_type();
    int size = ct_grouped_name_size(g_base_ctype);
    int dim_count;

    if (size > 0 && g_lex.tok.kind == ')') {
        *typep = type;
        *sizep = size;
        return 0;
    }
    dim_count = parse_type_name_declarator(type, typep, sizep, dims);
    if (size > 0)
        *sizep = size;
    return dim_count;
}

int parse_type_name_decl(int *typep, int *sizep)
{
    parse_type_name_dimensions(typep, sizep, NULL);
    return 1;
}


/* On this target, unsigned char promotes to int and unsigned int fits long. */
int type_is_unsigned(int t)
{
    return (t & TYPE_UNSIGNED) != 0;
}

int type_is_arith(int t)
{
    if (t & (TYPE_PTR | TYPE_PTR2 | TYPE_STRUCT)) return 0;
    return 1;
}

int promote_int_type(int t)
{
    if (!type_is_arith(t)) return t;
    if (type_is_float(t)) return t;
    if (type_is_long(t)) return t;
    if ((t & 15) == TYPE_CHAR || (t & 15) == TYPE_BOOL) return TYPE_INT;
    return (t & TYPE_UNSIGNED) ? (TYPE_INT | TYPE_UNSIGNED) : TYPE_INT;
}

int common_arith_type(int a, int b)
{
    a = promote_int_type(a);
    b = promote_int_type(b);

    if (type_is_float(a) || type_is_float(b))
        return TYPE_FLOAT;

    if (type_is_long(a) || type_is_long(b)) {
        /* unsigned long dominates; otherwise signed long can hold all
         * 16-bit unsigned values on this target. */
        if ((type_is_long(a) && type_is_unsigned(a)) ||
            (type_is_long(b) && type_is_unsigned(b)))
            return TYPE_LONG | TYPE_UNSIGNED;
        return TYPE_LONG;
    }

    if (type_is_unsigned(a) || type_is_unsigned(b))
        return TYPE_INT | TYPE_UNSIGNED;
    return TYPE_INT;
}
