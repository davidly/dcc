/**
 * @file dcc_ctype.c
 * @brief The table of derived types.
 *
 * A C type of any depth is an index into this table: a scalar or struct, or a
 * pointer, array or function over another entry. Each distinct type has one
 * entry, so two types are the same exactly if their indices are equal. The int
 * that the rest of the compiler calls a type (see TYPE_* in dcc.h) is computed
 * from an entry by ct_code(); it cannot say a third pointer level or a row
 * behind a pointer.
 *
 * Entries are never removed: a look-ahead that parses the same text again finds
 * the same ones. Index 0 is no type.
 */
#include "dcc.h"

struct CType {
    int kind;
    int target;     /* pointee, element or result; the type code of a CT_BASE */
    int count;      /* CT_ARRAY: elements, 0 unknown, -1 known only at run time */
    int proto;      /* CT_FUNCTION: first parameter list entry of ct_params, or -1 without a prototype */
    int nparams;
    int variadic;
    int next;       /* next entry of the same hash bucket */
};

static struct CType *ctypes;
static int nctypes;
static int cap_ctypes;
static int *ct_buckets;     /* cap_ctypes of them, a power of two */
static int *ct_params;
static int nct_params;
static int cap_ct_params;

static unsigned ct_hash(const struct CType *t, const int *params)
{
    unsigned h = (unsigned)t->kind;
    int i;

    h = h * 31u + (unsigned)t->target;
    h = h * 31u + (unsigned)t->count;
    h = h * 31u + (unsigned)t->nparams;
    h = h * 31u + (unsigned)t->variadic;
    for (i = 0; i < t->nparams; ++i)
        h = h * 31u + (unsigned)params[i];
    return h ^ (h >> 15);
}

static int *ct_grow_ints(int *old, int used, int cap)
{
    int *grown = (int *)xmalloc((size_t)cap * sizeof(*grown));

    if (used > 0)
        memcpy(grown, old, (size_t)used * sizeof(*grown));
    free(old);
    return grown;
}

static void ct_grow(void)
{
    int cap = cap_ctypes ? cap_ctypes * 2 : 256;
    struct CType *grown = (struct CType *)xmalloc((size_t)cap * sizeof(*grown));
    int i;

    if (nctypes > 0)
        memcpy(grown, ctypes, (size_t)nctypes * sizeof(*grown));
    else
        memset(&grown[0], 0, sizeof(grown[0]));
    free(ctypes);
    ctypes = grown;
    cap_ctypes = cap;
    if (nctypes == 0)
        nctypes = 1;
    ct_buckets = ct_grow_ints(ct_buckets, 0, cap);
    memset(ct_buckets, 0, (size_t)cap * sizeof(*ct_buckets));
    for (i = 1; i < nctypes; ++i) {
        unsigned slot = ct_hash(&ctypes[i], ct_params + ctypes[i].proto * (ctypes[i].nparams > 0)) &
                        (unsigned)(cap - 1);

        ctypes[i].next = ct_buckets[slot];
        ct_buckets[slot] = i;
    }
}

static int ct_find(struct CType *t, const int *params)
{
    unsigned slot;
    int i;

    if (nctypes == cap_ctypes)
        ct_grow();
    slot = ct_hash(t, params) & (unsigned)(cap_ctypes - 1);
    for (i = ct_buckets[slot]; i != 0; i = ctypes[i].next)
        if (ctypes[i].kind == t->kind && ctypes[i].target == t->target &&
            ctypes[i].count == t->count && ctypes[i].nparams == t->nparams &&
            ctypes[i].variadic == t->variadic && (ctypes[i].proto < 0) == (t->proto < 0) &&
            (t->nparams == 0 ||
             memcmp(ct_params + ctypes[i].proto, params, (size_t)t->nparams * sizeof(*params)) == 0))
            return i;
    if (t->nparams > 0) {
        while (nct_params + t->nparams > cap_ct_params) {
            cap_ct_params = cap_ct_params ? cap_ct_params * 2 : 256;
            ct_params = ct_grow_ints(ct_params, nct_params, cap_ct_params);
        }
        t->proto = nct_params;
        memcpy(ct_params + nct_params, params, (size_t)t->nparams * sizeof(*params));
        nct_params += t->nparams;
    }
    t->next = ct_buckets[slot];
    ctypes[nctypes] = *t;
    ct_buckets[slot] = nctypes;
    return nctypes++;
}

static int ct_derived(int kind, int target, int count)
{
    struct CType t;

    if (target == 0)
        return 0;
    memset(&t, 0, sizeof(t));
    t.kind = kind;
    t.target = target;
    t.count = count;
    return ct_find(&t, NULL);
}

int ct_pointer(int target)
{
    return ct_derived(CT_POINTER, target, 0);
}

int ct_array(int element, int count)
{
    return ct_derived(CT_ARRAY, element, count);
}

int ct_function(int result, const int *params, int nparams, int variadic, int has_proto)
{
    struct CType t;

    if (result == 0)
        return 0;
    memset(&t, 0, sizeof(t));
    t.kind = CT_FUNCTION;
    t.target = result;
    t.proto = has_proto ? 0 : -1;
    t.nparams = nparams;
    t.variadic = variadic;
    return ct_find(&t, params);
}

/* The entry of a type code: its pointer levels over a scalar or struct. */
int ct_from_code(int code)
{
    int depth = type_ptr_depth(code);
    int t = ct_derived(CT_BASE, code & ~(TYPE_PTR | TYPE_PTR2), 0);

    while (depth-- > 0)
        t = ct_pointer(t);
    return t;
}

/* The entry of the base type read last, with the pointers that the caller read
 * after it and that `code` holds. */
int ct_base(int code)
{
    int t = g_base_ctype;
    int levels = type_ptr_depth(code) - type_ptr_depth(ct_code(t));

    while (levels-- > 0)
        t = ct_pointer(t);
    return t;
}

int ct_kind(int t)
{
    return t > 0 ? ctypes[t].kind : CT_NONE;
}

int ct_target(int t)
{
    return t > 0 && ctypes[t].kind != CT_BASE ? ctypes[t].target : 0;
}

/* The elements of an array type: 0 unknown, -1 known only at run time. */
int ct_count(int t)
{
    return ct_kind(t) == CT_ARRAY ? ctypes[t].count : 0;
}

/* The bytes of an object of the type; 0 if they are not known. */
int ct_size(int t)
{
    int count = 1;
    int size;

    for (; ct_kind(t) == CT_ARRAY; t = ct_target(t))
        if (ctypes[t].count <= 0 || !target_size_multiply(count, ctypes[t].count, &count))
            return 0;
    size = ct_kind(t) == CT_POINTER ? 2 : ct_kind(t) == CT_BASE ? type_size(ctypes[t].target) : 0;
    return size > 0 && target_size_multiply(count, size, &size) ? size : 0;
}

/* What a parameter declared with the type has: arrays and functions become pointers. */
int ct_parameter(int t)
{
    if (ct_kind(t) == CT_ARRAY)
        return ct_pointer(ct_target(t));
    return ct_kind(t) == CT_FUNCTION ? ct_pointer(t) : t;
}

/* Does the type hold an array behind a pointer or a function result? The type
 * code and the dimensions of a symbol do not say so in full. */
int ct_has_row(int t)
{
    int behind = 0;

    for (; t > 0 && ctypes[t].kind != CT_BASE; t = ctypes[t].target) {
        if (ctypes[t].kind == CT_ARRAY && behind)
            return 1;
        behind |= ctypes[t].kind != CT_ARRAY;
    }
    return 0;
}

/* `T *v` where T is an array of pointers to pointers: the type code has no room
 * for the third level, and v looks like a T. Hides the array of the typedef, so
 * that v is no array; ct_settle_row() gives it the row. */
int ct_hide_typedef_array(int base, int t)
{
    if (ct_kind(base) != CT_ARRAY || type_ptr_depth(g_typedef_base_type) < 2)
        return 0;
    while (ct_kind(t) == CT_ARRAY && t != base)
        t = ct_target(t);
    if (ct_kind(t) != CT_POINTER)
        return 0;
    g_typedef_array_len = 0;
    g_typedef_array_dim_count = 0;
    return 1;
}

/* Whether the type has an array behind a pointer. */
static int row_behind_pointer(int t)
{
    for (; ct_kind(t) == CT_POINTER || ct_kind(t) == CT_ARRAY; t = ct_target(t))
        if (ct_kind(t) == CT_POINTER && ct_kind(ct_target(t)) == CT_ARRAY)
            return 1;
    return 0;
}

/* Sets g_ptr_array_* to the row of a declared object from its type. The parser
 * has collected the dimensions of the declarator and of its typedefs, which the
 * type code cannot tell apart behind a second pointer. */
void ct_settle_row(int t)
{
    int in_array = ct_kind(t) == CT_ARRAY;
    int row;
    int i;

    if (!ct_has_row(t))
        return;
    while (ct_kind(t) == CT_ARRAY || ct_kind(t) == CT_FUNCTION)
        t = ct_target(t);
    row = ct_target(t);
    if (ct_kind(t) != CT_POINTER || ct_kind(row) != CT_ARRAY) {
        g_ptr_array_dim_count = 0;
        return;
    }
    if (in_array)
        return;
    i = ct_dimensions(row, g_ptr_array_dims, MAX_ARRAY_DIMS);
    if (i > 0) {
        g_ptr_array_dim_count = i;
        g_ptr_array_elem_size = row_bytes(ct_code(row), g_ptr_array_dims, i);
        return;
    }
    /* Without a length the table alone has the row, and the dimensions may be
     * those of an array behind the row's own pointers. A runtime length stays. */
    while (ct_kind(row) == CT_ARRAY && ct_count(row) > 0)
        row = ct_target(row);
    if (ct_count(row) == 0 && row_behind_pointer(ct_target(row)))
        g_ptr_array_dim_count = 0;
}

/* What an expression of the type is as a value: an array is a pointer to its
 * first element, and a function a pointer to it. */
int ct_value(int t)
{
    return ct_parameter(t);
}

/* What `*` and `[]` give for the type, and what a call gives. */
int ct_element(int t)
{
    t = ct_value(t);
    return ct_kind(t) == CT_POINTER ? ct_target(t) : 0;
}

int ct_result(int t)
{
    if (ct_kind(t) == CT_POINTER)
        t = ct_target(t);
    return ct_kind(t) == CT_FUNCTION ? ct_target(t) : 0;
}

/* Does `*` of the type give a function? */
int ct_points_to_function(int t)
{
    return ct_kind(ct_element(t)) == CT_FUNCTION;
}

/* A function pointer whose type code and prototype say everything. */
int ct_is_plain_function_pointer(int t)
{
    return ct_points_to_function(t) && !ct_has_row(t) && ct_deep_levels(ct_result(t)) == 0;
}

/* The bounds of an array type, outermost first; 0 if one is not known. */
int ct_dimensions(int t, int *dims, int max)
{
    int n = 0;

    for (; ct_kind(t) == CT_ARRAY; t = ct_target(t)) {
        if (n >= max || ctypes[t].count <= 0)
            return 0;
        dims[n++] = ctypes[t].count;
    }
    return n;
}

/* The type code: an array has that of its innermost element, a function that of
 * its result, and more than two pointer levels are two. */
int ct_code(int t)
{
    int levels = 0;

    while (t > 0 && ctypes[t].kind != CT_BASE) {
        if (ctypes[t].kind == CT_POINTER)
            ++levels;
        t = ctypes[t].target;
    }
    if (t <= 0)
        return 0;
    t = ctypes[t].target;
    return levels == 0 ? t : t | TYPE_PTR | (levels > 1 ? TYPE_PTR2 : 0);
}

/* The declarator reader. It follows the grammar, so it takes any nesting that C
 * allows, and it returns the type of the whole declarator. */

static int ct_read_pointers(int type)
{
    while (accept('*')) {
        skip_type_qualifiers();
        type = ct_pointer(type);
    }
    return type;
}

static int ct_read_declarator(int type);

#define CT_MAX_DEPTH 200
static int ct_depth;
static int ct_reading;      /* a struct body in a declarator reads no declarator again */
static int ct_unsized;      /* a name read ahead had a sizeof whose size is not known */

/* Skips to the token after the ')' that closes an open '('. */
static void ct_skip_parenthesis(void)
{
    int depth = 1;

    while (depth > 0 && g_lex.tok.kind != TOK_EOF) {
        if (g_lex.tok.kind == '(')
            ++depth;
        else if (g_lex.tok.kind == ')')
            --depth;
        next_token();
    }
}

/* A parameter list after its '(', up to and with the ')'. */
static int ct_read_function(int result)
{
    int params[MAX_PROTO_PARAMS];
    int n = 0;
    int variadic = 0;

    if (accept(')'))
        return ct_function(result, NULL, 0, 0, 0);
    if (!starts_type() && g_lex.tok.kind != TOK_ELLIPSIS) {
        ct_skip_parenthesis();      /* names only: no prototype */
        return ct_function(result, NULL, 0, 0, 0);
    }
    do {
        int type;

        if (accept(TOK_ELLIPSIS)) {
            variadic = 1;
            break;
        }
        parse_base_type();
        type = ct_parameter(ct_read_declarator(g_base_ctype));
        if (n == 0 && g_lex.tok.kind == ')' && ct_code(type) == TYPE_VOID)
            break;
        if (n < MAX_PROTO_PARAMS)
            params[n++] = type;
    } while (accept(','));
    if (!accept(')'))
        ct_skip_parenthesis();
    return ct_function(result, params, n, variadic, 1);
}

/* `[*]`: a run-time bound that a prototype does not name. */
static int ct_skip_star_bound(void)
{
    LexState start = lex_save();

    if (accept('*') && accept(']'))
        return 1;
    lex_restore(&start);
    return 0;
}

/* The suffixes of a direct declarator. The first one is the outermost. */
static int ct_read_suffixes(int type)
{
    int count;

    if (accept('[')) {
        count = 0;
        skip_parameter_array_qualifiers();
        if (g_lex.tok.kind == ']') {
            next_token();
        } else if (ct_skip_star_bound()) {
            count = -1;
        } else if (array_dim_has_runtime_identifier()) {
            skip_array_dim_to_close();
            count = -1;
        } else {
            count = parse_typed_array_bound_expr();
            expect(']');
        }
        return ct_array(ct_read_suffixes(type), count);
    }
    return accept('(') ? ct_read_function(type) : type;
}

/* Does the '(' just read open a declarator, not a parameter list? */
static int ct_groups(void)
{
    return g_lex.tok.kind == '*' || g_lex.tok.kind == '(' || g_lex.tok.kind == '[' ||
           (g_lex.tok.kind == TOK_ID && !starts_type());
}

static int ct_read_declarator(int type)
{
    LexState start;

    /* Deeper nesting than any program has: the type is not known. */
    if (++ct_depth > CT_MAX_DEPTH)
        return 0;

    type = ct_read_pointers(type);
    accept(TOK_FASTCALL);
    if (accept(TOK_ID))
        return ct_read_suffixes(type);
    start = lex_save();
    if (accept('(') && ct_groups()) {
        LexState inside = lex_save();
        LexState end;

        /* What follows the ')' applies to the type before the '('. */
        ct_skip_parenthesis();
        type = ct_read_suffixes(type);
        end = lex_save();
        lex_restore(&inside);
        type = ct_read_declarator(type);
        lex_restore(&end);
        return type;
    }
    lex_restore(&start);
    return ct_read_suffixes(type);
}

/* The type of the declarator at the lexer over the type `base`; 0 if it is not
 * known. Changes nothing: the lexer and the parser's globals are put back.
 * `end` gets the lexer after the declarator if it is not NULL. */
static int ct_look_ahead(int base, LexState *end)
{
    LexState start = lex_save();
    DeclState decl = g_decl;
    TypedefParseState typedef_state;
    FrameState frame = g_frame;     /* a compound literal in a bound takes a slot */
    FunctionPassState pass = g_func_pass;
    int long_suffix = g_tok_long_suffix;
    int unsigned_suffix = g_tok_unsigned_suffix;
    int base_calls = g_base_type_calls;
    int was_enum = g_parse_type_was_enum;
    int diagnostics = g_diag_error_count;
    int base_ctype = g_base_ctype;
    int structs = nstruct_defs;
    int fields = nfield_defs;
    int enums = nenum_consts;
    int anonymous = g_anon_struct_counter;
    int unsized = ct_unsized;
    struct StructDef *defs;
    int type;

    if (base == 0 || ct_reading)
        return 0;
    ct_depth = 0;
    ct_reading = 1;
    ct_unsized = 0;
    /* The parser mentions and defines the structs of a parameter list or a
     * bound again, under the same numbers. */
    defs = (struct StructDef *)xmalloc(sizeof(struct_defs));
    memcpy(defs, struct_defs, sizeof(struct_defs));
    typedef_parse_save(&typedef_state);
    asm_suppress_depth++;
    type = ct_read_declarator(base);
    if (end != NULL)
        *end = lex_save();
    asm_suppress_depth--;
    ct_reading = 0;
    if (ct_unsized)
        type = 0;
    ct_unsized = unsized;
    typedef_parse_restore(&typedef_state);
    lex_restore(&start);
    g_decl = decl;
    g_frame = frame;
    g_func_pass = pass;
    g_tok_long_suffix = long_suffix;
    g_tok_unsigned_suffix = unsigned_suffix;
    g_base_type_calls = base_calls;
    g_parse_type_was_enum = was_enum;
    g_diag_error_count = diagnostics;
    g_base_ctype = base_ctype;
    memcpy(struct_defs, defs, sizeof(struct_defs));
    free(defs);
    nstruct_defs = structs;
    nfield_defs = fields;
    nenum_consts = enums;
    g_anon_struct_counter = anonymous;
    return type;
}

int ct_declarator(int base)
{
    return ct_look_ahead(base, NULL);
}

/* The size of the grouped type name that follows its base type `base` in a
 * sizeof; 0 if nothing is grouped, or if it is a compound literal. In a
 * declarator that is itself only read ahead, the lexer moves to the ')' behind
 * the name, whether its size is known or not: reading it twice at every level
 * would take exponential time. The name that is not read ahead is read again
 * for its diagnostics, which makes n nested names cost n * n * n. */
int ct_grouped_name_size(int base)
{
    LexState start = lex_save();
    LexState end;
    int reading = ct_reading;
    int depth = ct_depth;
    int type = 0;

    while (accept('*'))
        skip_type_qualifiers();
    if (base != 0 && g_lex.tok.kind == '(') {
        int named;

        lex_restore(&start);
        ct_reading = 0;
        type = ct_look_ahead(base, &end);
        ct_reading = reading;
        ct_depth = depth;
        lex_restore(&end);
        named = g_lex.tok.kind == ')';
        if (named) {
            next_token();
        } else if (reading) {
            /* A syntax error, which the last reading reports. */
            ct_unsized = 1;
            return 0;
        }
        if (!named || g_lex.tok.kind == '{') {
            named = 0;
            type = 0;
        }
        if (named && reading) {
            if (ct_size(type) <= 0)
                ct_unsized = 1;
            lex_restore(&end);
            return ct_size(type);
        }
    }
    lex_restore(&start);
    return ct_size(type);
}

/* The pointer levels of a type that has more than the two its code can hold,
 * or 0. An array has one more than its elements, as a value. The code does not
 * tell a pointer to a function pointer from a function pointer whose result is
 * a pointer, so two levels are enough there. */
int ct_deep_levels(int t)
{
    int levels = ct_kind(t) == CT_ARRAY;

    while (ct_kind(t) == CT_ARRAY)
        t = ct_target(t);
    for (; ct_kind(t) == CT_POINTER; t = ct_target(t))
        ++levels;
    if (ct_kind(t) == CT_FUNCTION)
        return levels > 1 ? levels : 0;
    return levels > 2 && ct_kind(t) == CT_BASE ? levels : 0;
}

/* Whether a symbol or a member keeps its entry: the type code has no place for
 * all of it, as for every function. */
int ct_is_kept(int t)
{
    if (ct_has_row(t) || ct_deep_levels(t) != 0)
        return 1;
    while (ct_kind(t) == CT_POINTER || ct_kind(t) == CT_ARRAY)
        t = ct_target(t);
    return ct_kind(t) == CT_FUNCTION;
}

/* The type of the declarator at the lexer if the older fields may not hold all
 * of it: something is grouped, or the base type names an array or a function. */
int ct_declarator_if_needed(int base)
{
    int t = base;
    int levels = 0;
    int function = 0;

    for (; ct_kind(t) != CT_BASE && ct_kind(t) != CT_ARRAY && t > 0; t = ct_target(t)) {
        levels += ct_kind(t) == CT_POINTER;
        function |= ct_kind(t) == CT_FUNCTION;
    }
    if (ct_kind(t) != CT_ARRAY && !ct_audit_enabled()) {
        LexState start = lex_save();
        int grouped;

        while (accept('*')) {
            skip_type_qualifiers();
            ++levels;
        }
        grouped = g_lex.tok.kind == '(' || levels > 1 || function;
        lex_restore(&start);
        if (!grouped)
            return 0;
    }
    return ct_declarator(base);
}

/* The type name of a cast at the lexer. */
int ct_type_name(void)
{
    LexState start = lex_save();
    DeclState decl = g_decl;
    TypedefParseState typedef_state;
    int type;

    typedef_parse_save(&typedef_state);
    parse_base_type();
    type = ct_declarator(g_base_ctype);
    typedef_parse_restore(&typedef_state);
    g_decl = decl;
    lex_restore(&start);
    return type;
}

int ct_audit_enabled(void)
{
    static int enabled = -1;

    if (enabled < 0)
        enabled = getenv("DCC_CTYPE_AUDIT") != NULL;
    return enabled;
}

static void ct_print(int t)
{
    int i;

    switch (ct_kind(t)) {
    case CT_POINTER:
        fputs("pointer to ", stderr);
        break;
    case CT_ARRAY:
        fprintf(stderr, "array %d of ", ctypes[t].count);
        break;
    case CT_FUNCTION:
        fputs("function(", stderr);
        for (i = 0; i < ctypes[t].nparams; ++i) {
            fputs(i ? ", " : "", stderr);
            ct_print(ct_params[ctypes[t].proto + i]);
        }
        fputs(") to ", stderr);
        break;
    case CT_BASE:
        fprintf(stderr, "%d", ctypes[t].target);
        return;
    default:
        fputs("none", stderr);
        return;
    }
    ct_print(ctypes[t].target);
}

/* Compares a declaration's table type with what the older fields say: its type
 * code and the dimensions of the array, or of the row that a pointer points to. */
void ct_audit(const char *what, const char *name, int t, int code, const int *dims, int dim_count)
{
    int array = t;
    int i;
    int same = t == 0 || ct_code(t) == code;

    if (dim_count > 0) {
        if (ct_kind(array) != CT_ARRAY)
            array = ct_target(array);
        for (i = 0; t != 0 && i < dim_count; ++i, array = ct_target(array))
            same &= ct_kind(array) == CT_ARRAY &&
                    (ctypes[array].count == dims[i] || ctypes[array].count <= 0 || dims[i] <= 0);
        same &= t == 0 || ct_kind(array) != CT_ARRAY;
    } else {
        same &= ct_kind(t) != CT_ARRAY && (ct_kind(t) != CT_POINTER || ct_kind(ct_target(t)) != CT_ARRAY);
    }
    if (t != 0 && same)
        return;
    fprintf(stderr, "CTYPE %s %s:%d %s: ", t == 0 ? "unknown" : "differs", g_lex.tok.file, g_lex.tok_line, what);
    fprintf(stderr, "%s code %d dims", name, code);
    for (i = 0; i < dim_count; ++i)
        fprintf(stderr, " %d", dims[i]);
    fputs("; table: ", stderr);
    ct_print(t);
    fputc('\n', stderr);
}
