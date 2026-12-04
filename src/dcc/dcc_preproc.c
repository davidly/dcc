/**
 * @file dcc_preproc.c
 * @brief Implements directive handling, macro expansion, and tokenization.
 *
 * @par Role
 * Owns the macro table and conditional stack, processes active directives and
 * pragmas, expands object/function/variadic macros with stringize and paste,
 * rewrites source ranges safely, decodes literals, and supplies the parser's
 * one-token lexer with save/restore support.
 *
 * @par Key entry points
 * next_token(), parse_preprocessor_line(), add_define(), remove_define(),
 * macro_expand_argument_text(), parse_escape_string_char(), lex_save(), and
 * lex_restore().
 *
 * @par Boundary
 * dcc.c owns recursive include expansion and the initial inactive-source
 * filter; dcc_pp_expr.c evaluates directive expressions. C grammar and
 * production body generation are outside this module.
 */

#include "dcc.h"
#include "dcc_preproc_internal.h"

#define MACRO_PLACEMARKER '\002'

#define MAX_MACRO_PUSH 64
#define MAX_ASM_SEEN_LINES 4096

struct MacroPushEntry {
    char name[64];
    int was_defined;
    struct Def def;
};

static struct MacroPushEntry macro_push_stack[MAX_MACRO_PUSH];
static int nmacro_push_stack;

/* #asm lines are single-emission constructs: parser scans may revisit the
 * same filtered-source offset, but the corresponding assembly line should be
 * buffered once per translation unit. */
static long asm_seen_lines[MAX_ASM_SEEN_LINES];
static int n_asm_seen_lines;

static int asm_line_was_seen(long pos)
{
    int i;
    for (i = 0; i < n_asm_seen_lines; i++) {
        if (asm_seen_lines[i] == pos)
            return 1;
    }
    return 0;
}

static void mark_asm_line_seen(long pos)
{
    if (n_asm_seen_lines >= MAX_ASM_SEEN_LINES)
        fatal("too many #asm lines (exceeded MAX_ASM_SEEN_LINES)");
    asm_seen_lines[n_asm_seen_lines++] = pos;
}

/* Reset the #asm de-duplication state.  Called once per compile (where posi is
 * reset) so saved positions never leak across translation units. */
void pp_reset_asm_dedupe(void)
{
    n_asm_seen_lines = 0;
}

int find_define(const char *name)
{
    int i;
    for (i = ndefs - 1; i >= 0; --i)
        if (!strcmp(defs[i].name, name)) return i;
    return -1;
}

void add_define_ex(const char *name, const char *value, int is_func, int nargs, char params[8][32])
{
    int i;
    int j;

    i = find_define(name);
    if (i < 0) {
        if (ndefs >= MAX_DEFINES) fatal("too many defines");
        i = ndefs++;
        memset(&defs[i], 0, sizeof(defs[i]));
        strncpy(defs[i].name, name, sizeof(defs[i].name) - 1);
    }

    defs[i].is_func = is_func;
    defs[i].nargs = nargs;
    for (j = 0; j < 8; ++j)
        defs[i].params[j][0] = 0;
    for (j = 0; j < nargs && j < 8; ++j) {
        strncpy(defs[i].params[j], params[j], sizeof(defs[i].params[j]) - 1);
        defs[i].params[j][sizeof(defs[i].params[j]) - 1] = 0;
    }
    /* C99 variadic macro: the parameter-list parser appends "__VA_ARGS__" as
     * the last param when it sees `...`, so that marks the macro variadic. */
    defs[i].is_variadic = nargs > 0 && !strcmp(defs[i].params[nargs - 1], "__VA_ARGS__");

    strncpy(defs[i].value, value, sizeof(defs[i].value) - 1);
    defs[i].value[sizeof(defs[i].value) - 1] = 0;
}

void add_define(const char *name, const char *value)
{
    char dummy[8][32];
    memset(dummy, 0, sizeof(dummy));
    add_define_ex(name, value, 0, 0, dummy);
}

void remove_define(const char *name)
{
    int i;
    int j;

    i = find_define(name);
    if (i < 0)
        return;

    for (j = i; j + 1 < ndefs; ++j)
        defs[j] = defs[j + 1];
    ndefs--;
}

static int parse_pragma_macro_name(const char *line, const char *op, char *name, int namesz)
{
    int oi;

    while (*line && isspace((unsigned char)*line))
        line++;
    while (*op) {
        if (*line++ != *op++)
            return 0;
    }
    while (*line && isspace((unsigned char)*line))
        line++;
    if (*line++ != '(')
        return 0;
    while (*line && isspace((unsigned char)*line))
        line++;
    if (*line++ != '"')
        return 0;

    oi = 0;
    while (*line && *line != '"' && oi < namesz - 1)
        name[oi++] = *line++;
    name[oi] = 0;
    if (*line != '"')
        return 0;
    line++;
    while (*line && isspace((unsigned char)*line))
        line++;
    return name[0] && *line == ')';
}

static int parse_pragma_stack_check(const char *line, int *enabled)
{
    const char *op;

    while (*line && isspace((unsigned char)*line))
        line++;
    op = "stack_check";
    while (*op) {
        if (*line++ != *op++)
            return 0;
    }
    while (*line && isspace((unsigned char)*line))
        line++;
    if (*line++ != '(')
        return 0;
    while (*line && isspace((unsigned char)*line))
        line++;

    if (!strncmp(line, "on", 2) && !is_ident_char((unsigned char)line[2])) {
        line += 2;
        *enabled = 1;
    } else if (!strncmp(line, "off", 3) && !is_ident_char((unsigned char)line[3])) {
        line += 3;
        *enabled = 0;
    } else {
        return 0;
    }

    while (*line && isspace((unsigned char)*line))
        line++;
    return *line == ')';
}

static void pp_push_macro(const char *name)
{
    int di;
    size_t namelen;
    struct MacroPushEntry *e;

    if (nmacro_push_stack >= MAX_MACRO_PUSH)
        fatal("too many pushed macros");

    e = &macro_push_stack[nmacro_push_stack++];
    memset(e, 0, sizeof(*e));
    namelen = strlen(name);
    if (namelen > sizeof(e->name) - 1)
        namelen = sizeof(e->name) - 1;
    memcpy(e->name, name, namelen);

    di = find_define(name);
    if (di >= 0) {
        e->was_defined = 1;
        e->def = defs[di];
    }
}

static void pp_pop_macro(const char *name)
{
    int si;
    int di;
    int j;
    struct MacroPushEntry saved;

    for (si = nmacro_push_stack - 1; si >= 0; --si) {
        if (!strcmp(macro_push_stack[si].name, name))
            break;
    }
    if (si < 0)
        return;

    saved = macro_push_stack[si];
    for (j = si; j + 1 < nmacro_push_stack; ++j)
        macro_push_stack[j] = macro_push_stack[j + 1];
    nmacro_push_stack--;

    if (!saved.was_defined) {
        remove_define(name);
        return;
    }

    di = find_define(name);
    if (di >= 0) {
        defs[di] = saved.def;
    } else {
        if (ndefs >= MAX_DEFINES)
            fatal("too many defines");
        defs[ndefs++] = saved.def;
    }
}

static void handle_pragma_line(const char *line)
{
    while (isspace((unsigned char)*line)) ++line;
    if (bank_api_file && !strncmp(line, "dcc bank_buffer", 15) &&
        isspace((unsigned char)line[15])) {
        fprintf(bank_api_file, "B %s\n", line + 16);
        return;
    }
    if (bank_api_file && !strncmp(line, "dcc bank_record", 15) &&
        isspace((unsigned char)line[15])) {
        fprintf(bank_api_file, "T %s\n", line + 16);
        return;
    }
    char name[64];
    int stack_check_enabled;

    if (parse_pragma_macro_name(line, "push_macro", name, sizeof(name))) {
        pp_push_macro(name);
        return;
    }
    if (parse_pragma_macro_name(line, "pop_macro", name, sizeof(name))) {
        pp_pop_macro(name);
        return;
    }
    if (parse_pragma_stack_check(line, &stack_check_enabled)) {
        opt_stack_check = stack_check_enabled;
        return;
    }
}

void pp_recompute_active(void)
{
    if (if_sp <= 0) {
        pp_active = 1;
    } else {
        pp_active = if_parent_active[if_sp - 1] && if_this_active[if_sp - 1];
    }
}

void macro_expand_argument_text(const char *in, char *out, int outsz, int depth);

void parse_preprocessor_line(void)
{
    char word[32];
    char name[64];
    char val[MAX_MACRO_TEXT];
    int i, c;
    int parent;
    int cond;

    while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();

    i = 0;
    while (is_ident_char(peekc()) && i < (int)sizeof(word) - 1)
        word[i++] = (char)getc_src();
    word[i] = 0;

    /* A '#' where a directive keyword is expected means '##' was written at
     * the start of a line.  '##' is the token-paste operator and is only
     * valid inside a macro replacement list; at directive position it is
     * always a hard error, even inside an inactive #if block. */
    if (word[0] == 0 && peekc() == '#') {
        dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                 g_lex.line_no, g_lex.tok_start_pos, "'##' is not a valid preprocessor directive", NULL);
        while (peekc() && peekc() != '\n') getc_src();
        return;
    }

    if (!strcmp(word, "if")) {
        i = 0;
        while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
            val[i++] = (char)getc_src();
        val[i] = 0;
        strip_macro_replacement_comments(val);

        if (if_sp >= MAX_IFSTACK) {
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, "too many nested #if", NULL);
            while (peekc() && peekc() != '\n') getc_src();
            return;
        }

        parent = pp_active;
        cond = parent && pp_eval_simple_expr(val);

        if_parent_active[if_sp] = parent;
        if_this_active[if_sp] = cond ? 1 : 0;
        if_seen_else[if_sp] = 0;
        if_branch_taken[if_sp] = cond ? 1 : 0;
        if_sp++;
        pp_recompute_active();
    } else if (!strcmp(word, "ifdef") || !strcmp(word, "ifndef")) {
        while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();

        i = 0;
        while (is_ident_char(peekc()) && i < (int)sizeof(name) - 1)
            name[i++] = (char)getc_src();
        name[i] = 0;

        if (if_sp >= MAX_IFSTACK) {
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, "too many nested #if", NULL);
            while (peekc() && peekc() != '\n') getc_src();
            return;
        }

        parent = pp_active;
        cond = find_define(name) >= 0;
        if (!strcmp(word, "ifndef")) cond = !cond;

        if_parent_active[if_sp] = parent;
        if_this_active[if_sp] = cond ? 1 : 0;
        if_seen_else[if_sp] = 0;
        if_branch_taken[if_sp] = cond ? 1 : 0;
        if_sp++;
        pp_recompute_active();
    } else if (!strcmp(word, "elif")) {
        if (if_sp <= 0) {
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, "#elif without matching #if", NULL);
        } else {
            i = if_sp - 1;
            if (if_seen_else[i]) {
                if_this_active[i] = 0;
            } else {
                i = 0;
                while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                    val[i++] = (char)getc_src();
                val[i] = 0;
                strip_macro_replacement_comments(val);
                i = if_sp - 1;
                cond = if_parent_active[i] && !if_branch_taken[i] &&
                       pp_eval_simple_expr(val);
                if (!if_branch_taken[i] && cond) {
                    if_this_active[i] = 1;
                    if_branch_taken[i] = 1;
                } else {
                    if_this_active[i] = 0;
                }
            }
            pp_recompute_active();
        }
    } else if (!strcmp(word, "else")) {
        if (if_sp <= 0) {
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, "#else without matching #if", NULL);
        } else {
            i = if_sp - 1;
            if (!if_seen_else[i]) {
                if_this_active[i] = if_branch_taken[i] ? 0 : 1;
                if_branch_taken[i] = 1;
                if_seen_else[i] = 1;
            }
            pp_recompute_active();
        }
    } else if (!strcmp(word, "endif")) {
        if (if_sp > 0)
            if_sp--;
        else
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, "#endif without matching #if", NULL);
        pp_recompute_active();
    } else if (!strcmp(word, "line")) {
        int lno;
        int qi;
        char expanded[MAX_MACRO_TEXT];
        const char *lp;

        while (isspace((unsigned char)peekc()) && peekc() != '\n')
            getc_src();

        i = 0;
        while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
            val[i++] = (char)getc_src();
        val[i] = 0;
        macro_expand_argument_text(val, expanded, sizeof(expanded), 0);

        lp = expanded;
        while (*lp && isspace((unsigned char)*lp))
            lp++;

        lno = 0;
        if (isdigit((unsigned char)*lp)) {
            while (isdigit((unsigned char)*lp))
                lno = lno * 10 + *lp++ - '0';
            g_lex.line_no = lno - 1;
        }

        while (*lp && isspace((unsigned char)*lp))
            lp++;

        if (*lp == '"') {
            lp++;
            qi = 0;
            while (*lp && *lp != '"' && *lp != '\n' &&
                   qi < (int)sizeof(current_file_name) - 1)
                current_file_name[qi++] = *lp++;
            current_file_name[qi] = 0;
        }
    } else if (!strcmp(word, "include")) {
        /* #include directives are expanded before tokenisation by
         * preprocess_includes_file(); any that survive to here (e.g. inside
         * an inactive #ifdef block) are silently skipped. */
    } else if (!strcmp(word, "undef")) {
        if (pp_active) {
            while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();
            i = 0;
            while (is_ident_char(peekc()) && i < (int)sizeof(name) - 1)
                name[i++] = (char)getc_src();
            name[i] = 0;
            if (name[0]) remove_define(name);
        }
    } else if (!strcmp(word, "error")) {
        if (pp_active) {
            i = 0;
            while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                val[i++] = (char)getc_src();
            val[i] = 0;
            {
                char msg[MAX_MACRO_TEXT + 16];
                sprintf(msg, "#error %s", val);
                dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                             g_lex.line_no, g_lex.tok_start_pos, msg, NULL);
            }
        }
    } else if (!strcmp(word, "define")) {
        if (pp_active) {
            while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();

            i = 0;
            while (is_ident_char(peekc()) && i < (int)sizeof(name) - 1)
                name[i++] = (char)getc_src();
            name[i] = 0;

            /* Function-like macro: the '(' must immediately follow the name.
             * This is enough for forms such as:
             *     #define _countof( X ) ( sizeof( X ) / sizeof( X[0] ) )
             */
            if (peekc() == '(') {
                char params[8][32];
                int nargs;
                int pi;
                int pp;

                memset(params, 0, sizeof(params));
                nargs = 0;
                getc_src();

                while (peekc() && peekc() != ')' && peekc() != '\n') {
                    while (isspace((unsigned char)peekc()) && peekc() != '\n')
                        getc_src();
                    if (peekc() == ')')
                        break;

                    /* C99 variadic marker `...`: none of the identifier,
                     * whitespace, comma, or ')' cases above consume a '.',
                     * so without this the loop would spin on it forever.
                     * Bind the trailing arguments to the implicit name
                     * __VA_ARGS__, which the rest of the macro engine then
                     * treats as an ordinary parameter. */
                    if (peekc() == '.' && g_lex.posi + 2 < src_len &&
                        src[g_lex.posi + 1] == '.' && src[g_lex.posi + 2] == '.') {
                        getc_src();
                        getc_src();
                        getc_src();
                        if (nargs < MAX_MACRO_ARGS) {
                            strcpy(params[nargs], "__VA_ARGS__");
                            nargs++;
                        }
                        while (isspace((unsigned char)peekc()) && peekc() != '\n')
                            getc_src();
                        if (peekc() == ',')
                            getc_src();
                        continue;
                    }

                    {
                        char param[32];
                        pp = 0;
                        while (is_ident_char(peekc())) {
                            c = getc_src();
                            if (pp < 31)
                                param[pp++] = (char)c;
                        }
                        param[pp] = 0;
                        /* More parameters than MAX_MACRO_ARGS are diagnosed
                         * by the source filter (pp_check_define). */
                        if (param[0] && nargs < MAX_MACRO_ARGS)
                            strcpy(params[nargs++], param);
                    }

                    while (isspace((unsigned char)peekc()) && peekc() != '\n')
                        getc_src();
                    if (peekc() == ',') {
                        getc_src();
                    } else if (peekc() != 0 && peekc() != ')' && peekc() != '\n') {
                        /* Consume any stray character (notably the '.' of a
                         * C99 '...' variadic parameter list) so the loop always
                         * makes forward progress. Without this the parser spins
                         * forever on '...' because nothing else advances the
                         * cursor. Variadic macros are otherwise not implemented. */
                        getc_src();
                    }
                }
                if (peekc() == ')')
                    getc_src();

                while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();

                i = 0;
                while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                    val[i++] = (char)getc_src();
                val[i] = 0;
                strip_macro_replacement_comments(val);

                if (name[0]) add_define_ex(name, val, 1, nargs, params);
                (void)pi;
            } else {
                while (isspace((unsigned char)peekc()) && peekc() != '\n') getc_src();

                i = 0;
                while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                    val[i++] = (char)getc_src();
                val[i] = 0;
                strip_macro_replacement_comments(val);

                if (name[0]) add_define(name, val);
            }
        }
    } else if (!strcmp(word, "__asm_line")) {
        /* asm content smuggled from the filter pass as a pseudo-directive.
         * SOH (\001) separates the keyword from the original line content
         * so that all leading whitespace in the asm line is preserved.
         * Buffer into pending_asm_buf rather than writing directly: the
         * tokenizer may re-visit this position during scan_function_body()
         * pre-passes (which save/restore posi).  flush_pending_asm() is
         * called from finish_function_mir() and emit_data() to emit the
         * content exactly once at the correct output position. */
        char line[512]; int li = 0; int ch;
        if (peekc() == '\001') getc_src();
        while ((ch = peekc()) && ch != '\n') {
            if (li < (int)sizeof(line) - 1) line[li++] = (char)ch;
            getc_src();
        }
        line[li] = 0;
        if (!scan_mode && asm_suppress_depth == 0 && !asm_line_was_seen(g_lex.posi)) {
            /* Record the position before buffering so the dedup bookkeeping
             * never depends on whether the pending buffer had room. */
            mark_asm_line_seen(g_lex.posi);
            if (pending_asm_len + li + 2 >= (int)sizeof(pending_asm_buf))
                fatal("#asm block too large for pending buffer");
            memcpy(pending_asm_buf + pending_asm_len, line, (size_t)li);
            pending_asm_len += li;
            pending_asm_buf[pending_asm_len++] = '\n';
            /* If this line is "public _name", mark the C symbol as defined
             * so DCC won't emit a redundant extrn for it at end of file. */
            {
                const char *p = line;
                char cname[64]; int ci;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "public", 6) == 0 &&
                    (p[6] == ' ' || p[6] == '\t')) {
                    p += 7;
                    while (*p == ' ' || *p == '\t') p++;
                    if (*p == '_') {
                        p++;
                        ci = 0;
                        while (is_ident_char((unsigned char)*p) && ci < 63)
                            cname[ci++] = *p++;
                        cname[ci] = 0;
                        if (cname[0]) {
                            struct Sym *s = find_global(cname);
                            if (s) {
                                s->is_defined = 1;
                                s->needs_extrn = 0;
                            }
                        }
                    }
                }
            }
        }
        return;
    } else if (!strcmp(word, "warning")) {
        if (pp_active) {
            i = 0;
            while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                val[i++] = (char)getc_src();
            val[i] = 0;
            fprintf(stderr, "%s:%d: warning: #warning %s\n",
                    current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                    g_lex.line_no, val);
        }
    } else if (!strcmp(word, "pragma")) {
        if (pp_active) {
            i = 0;
            while ((c = peekc()) != 0 && c != '\n' && i < (int)sizeof(val) - 1)
                val[i++] = (char)getc_src();
            val[i] = 0;
            handle_pragma_line(val);
        }
    } else if (word[0] == 0) {
        /* null directive (#) is silently ignored */
    } else {
        /* Any other unrecognised directive is an error when active.
         * In an inactive block it is silently skipped so that unknown
         * directives in dead code do not cascade into spurious errors. */
        if (pp_active) {
            char msg[96];
            sprintf(msg, "unknown preprocessor directive '#%s'", word);
            dcc_error_at(current_file_name[0] ? current_file_name : (input_name ? input_name : "<input>"),
                         g_lex.line_no, g_lex.tok_start_pos, msg, NULL);
        }
    }

    while (peekc() && peekc() != '\n') getc_src();
}

/* Report a lexical error at source offset pos (a token's first character),
 * once: lookahead and the scan passes relex the same text. */
static void lex_error_at(long pos, const char *msg)
{
    static long reported[64];
    static long reported_generation[64];
    static int nreported;
    char file[256];
    int line;
    int i;

    for (i = 0; i < nreported; ++i)
        if (reported[i] == pos && reported_generation[i] == g_src_generation)
            return;
    /* A probe parse suppresses diagnostics; the real pass must still report. */
    if (nreported < 64 && asm_suppress_depth == 0) {
        reported[nreported] = pos;
        reported_generation[nreported++] = g_src_generation;
    }
    source_location_at(pos, file, sizeof(file), &line);
    dcc_error_at(file, line, pos, msg, NULL);
}

/* Whether the '#' at src[pos] begins a directive: only whitespace and block
 * comments may precede it on its line. A '#' later in a line (`int x #if`)
 * is an ordinary token and a syntax error, not a directive. */
static int pos_in_macro_expansion(long pos);

static int pp_hash_starts_line(long pos)
{
    long i = pos - 1;

    /* A macro's replacement is never a directive, even when it begins a
     * line: `#define w #if` then `w` is a stray '#' (C99 6.10.3.4p3). */
    if (pos_in_macro_expansion(pos))
        return 0;

    while (i >= 0) {
        char c = src[i];

        /* A newline an expansion carries over from its call's arguments
         * does not start a line: the text after the call is still mid-line. */
        if (c == '\n' && !pos_in_macro_expansion(i))
            return 1;
        if (c == '\n' || c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            --i;
            continue;
        }
        if (c == '/' && i > 0 && src[i - 1] == '*') {
            i -= 2;
            while (i > 0 && !(src[i - 1] == '/' && src[i] == '*'))
                --i;
            i -= 2;
            continue;
        }
        return 0;
    }
    return 1;
}

void skip_ws_and_comments(void)
{
    int c;

    for (;;) {
        c = peekc();

        while (isspace((unsigned char)c)) {
            getc_src();
            c = peekc();
        }

        if (c == '/' && g_lex.posi + 1 < src_len && src[g_lex.posi + 1] == '/') {
            while (peekc() && peekc() != '\n') getc_src();
            continue;
        }

        if (c == '/' && g_lex.posi + 1 < src_len && src[g_lex.posi + 1] == '*') {
            long start = g_lex.posi;
            int closed = 0;

            g_lex.posi += 2;
            while (peekc()) {
                if (peekc() == '*' && g_lex.posi + 1 < src_len && src[g_lex.posi + 1] == '/') {
                    g_lex.posi += 2;
                    closed = 1;
                    break;
                }
                getc_src();
            }
            if (!closed)
                lex_error_at(start, "unterminated comment");
            continue;
        }

        if (c == '#' && pp_hash_starts_line(g_lex.posi)) {
            getc_src();
            parse_preprocessor_line();
            continue;
        }

        if (!pp_active) {
            while (peekc() && peekc() != '\n')
                getc_src();
            continue;
        }

        break;
    }
}

int keyword_kind(const char *s)
{
    if (!strcmp(s, "int")) return TOK_INT;
    if (!strcmp(s, "short")) return TOK_SHORT;
    if (!strcmp(s, "long")) return TOK_LONG;
    if (!strcmp(s, "float")) return TOK_FLOAT;
    if (!strcmp(s, "_Bool")) return TOK_BOOL;
    if (!strcmp(s, "_Static_assert")) return TOK_STATIC_ASSERT;
    if (!strcmp(s, "_Noreturn")) return TOK_NORETURN;
    if (!strcmp(s, "char")) return TOK_CHAR;
    if (!strcmp(s, "void")) return TOK_VOID;
    if (!strcmp(s, "unsigned")) return TOK_UNSIGNED;
    if (!strcmp(s, "signed")) return TOK_SIGNED;
    if (!strcmp(s, "extern")) return TOK_EXTERN;
    if (!strcmp(s, "static")) return TOK_STATIC;
    if (!strcmp(s, "register")) return TOK_REGISTER;
    if (!strcmp(s, "auto")) return TOK_AUTO;
    if (!strcmp(s, "const")) return TOK_CONST;
    if (!strcmp(s, "volatile")) return TOK_VOLATILE;
    if (!strcmp(s, "if")) return TOK_IF;
    if (!strcmp(s, "else")) return TOK_ELSE;
    if (!strcmp(s, "while")) return TOK_WHILE;
    if (!strcmp(s, "for")) return TOK_FOR;
    if (!strcmp(s, "return")) return TOK_RETURN;
    if (!strcmp(s, "break")) return TOK_BREAK;
    if (!strcmp(s, "continue")) return TOK_CONTINUE;
    if (!strcmp(s, "sizeof")) return TOK_SIZEOF;
    if (!strcmp(s, "switch")) return TOK_SWITCH;
    if (!strcmp(s, "case")) return TOK_CASE;
    if (!strcmp(s, "default")) return TOK_DEFAULT;
    if (!strcmp(s, "typedef")) return TOK_TYPEDEF;
    if (!strcmp(s, "struct")) return TOK_STRUCT;
    if (!strcmp(s, "union")) return TOK_UNION;
    if (!strcmp(s, "enum"))  return TOK_ENUM;
    if (!strcmp(s, "goto"))  return TOK_GOTO;
    if (!strcmp(s, "do")) return TOK_DO;
    if (!strcmp(s, "inline")) return TOK_INLINE;
    if (!strcmp(s, "__fastcall")) return TOK_FASTCALL;
    return TOK_ID;
}

static void skip_gnu_attribute(void)
{
    int depth;
    int c;

    while (isspace((unsigned char)peekc()))
        getc_src();
    if (peekc() != '(')
        return;

    depth = 0;
    while ((c = getc_src()) != 0) {
        if (c == '"') {
            while (peekc() && peekc() != '"') {
                if (peekc() == '\\') {
                    getc_src();
                    if (peekc()) getc_src();
                } else {
                    getc_src();
                }
            }
            if (peekc() == '"') getc_src();
            continue;
        }
        if (c == '\'') {
            while (peekc() && peekc() != '\'') {
                if (peekc() == '\\') {
                    getc_src();
                    if (peekc()) getc_src();
                } else {
                    getc_src();
                }
            }
            if (peekc() == '\'') getc_src();
            continue;
        }
        if (c == '(')
            depth++;
        else if (c == ')') {
            depth--;
            if (depth <= 0)
                break;
        }
    }
}

int read_escape(void)
{
    int c;
    int v;
    c = getc_src();
    if (c == 'n') return '\n';
    if (c == 'r') return '\r';
    if (c == 't') return '\t';
    if (c == 'b') return '\b';
    if (c == 'f') return '\f';
    if (c == 'v') return '\v';
    if (c == 'a') return 7;
    if (c == '?') return '?';
    if (c == '\\') return '\\';
    if (c == '\'') return '\'';
    if (c == '"') return '"';
    if (c >= '0' && c <= '7') {
        v = c - '0';
        if (peekc() >= '0' && peekc() <= '7') {
            v = v * 8 + (getc_src() - '0');
            if (peekc() >= '0' && peekc() <= '7')
                v = v * 8 + (getc_src() - '0');
        }
        return v & 255;
    }
    if (c == 'x') {
        v = 0;
        while (isxdigit((unsigned char)peekc())) {
            int d = getc_src();
            if (d >= '0' && d <= '9') v = v * 16 + (d - '0');
            else if (d >= 'a' && d <= 'f') v = v * 16 + (d - 'a' + 10);
            else v = v * 16 + (d - 'A' + 10);
        }
        return v & 255;
    }
    return c;
}

long parse_number_string(const char *s)
{
    long v;
    int base;
    int digit;
    int i;
    int neg;

    v = 0;
    i = 0;
    neg = 0;

    if (s[i] == '-' || s[i] == '+') {
        neg = s[i] == '-';
        i++;
    }

    if (s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        base = 16;
        i += 2;
    } else if (s[i] == '0' && isdigit((unsigned char)s[i + 1])) {
        base = 8;
    } else {
        base = 10;
    }

    while (s[i]) {
        if (s[i] >= '0' && s[i] <= '9')
            digit = s[i] - '0';
        else if (s[i] >= 'a' && s[i] <= 'f')
            digit = s[i] - 'a' + 10;
        else if (s[i] >= 'A' && s[i] <= 'F')
            digit = s[i] - 'A' + 10;
        else
            break;
        if (digit >= base)
            break;
        v = v * base + digit;
        i++;
    }

    while (s[i] == 'u' || s[i] == 'U' || s[i] == 'l' || s[i] == 'L')
        i++;

    if (neg) v = -v;
    return v & 0xffffL;
}


unsigned long parse_float_literal_bits(const char *text)
{
    /* Stage-1 float support stores 32-bit IEEE single constants as opaque
     * data.  The host compiler is expected to use IEEE-754 float, which is
     * true for the supported Windows/Linux/macOS build hosts. */
    union {
        float f;
        unsigned char b[4];
    } u;
    double d;
    unsigned long v;

    d = atof(text);
    u.f = (float)d;
    v = ((unsigned long)u.b[0]) |
        ((unsigned long)u.b[1] << 8) |
        ((unsigned long)u.b[2] << 16) |
        ((unsigned long)u.b[3] << 24);
    return v;
}


int parse_escape_string_char(const char **ps)
{
    int c;

    c = (unsigned char)**ps;
    if (c == 0)
        return 0;
    *ps = *ps + 1;

    if (c != '\\')
        return c;

    c = (unsigned char)**ps;
    if (c == 0)
        return '\\';
    *ps = *ps + 1;

    if (c == 'n') return '\n';
    if (c == 'r') return '\r';
    if (c == 't') return '\t';
    if (c == 'b') return '\b';
    if (c == 'f') return '\f';
    if (c == 'v') return '\v';
    if (c == 'a') return 7;
    if (c == '\\') return '\\';
    if (c == '\'') return '\'';
    if (c == '"') return '"';

    if (c >= '0' && c <= '7') {
        int v;
        int n;
        v = c - '0';
        n = 1;
        while (n < 3 && **ps >= '0' && **ps <= '7') {
            v = v * 8 + (**ps - '0');
            *ps = *ps + 1;
            n++;
        }
        return v & 255;
    }

    if (c == 'x') {
        int v;
        v = 0;
        while (isxdigit((unsigned char)**ps)) {
            int d = (unsigned char)**ps;
            if (d >= '0' && d <= '9') d -= '0';
            else if (d >= 'a' && d <= 'f') d -= 'a' - 10;
            else d -= 'A' - 10;
            v = (v * 16 + d) & 255;
            *ps = *ps + 1;
        }
        return v;
    }

    return c;
}

int parse_charlit_string_value(const char *s, long *out)
{
    const char *p;
    int c;

    p = s;
    while (*p && isspace((unsigned char)*p))
        p++;

    if (*p != '\'')
        return 0;
    p++;

    c = parse_escape_string_char(&p);

    if (*p != '\'')
        return 0;
    p++;

    while (*p && isspace((unsigned char)*p))
        p++;

    if (*p != 0)
        return 0;

    *out = c & 255;
    return 1;
}


/* Macro names appearing inside their own replacement text must not be
 * expanded again.  The real C preprocessor tracks disabled macro tokens;
 * dcc uses textual reinsertion, so keep a small set of source ranges whose
 * tokens came from one macro replacement and suppress only that same macro
 * name while scanning the range.  This fixes cases such as:
 *     #define words G->words
 * where the member name in the replacement is intentionally the macro name.
 */
/* The set grows as needed: dropping a range would let its text expand the
 * macro again, and a later rescan of it then expands without bound. */
struct DisabledMacroRange {
    long start;
    long end;
    char name[64];
};
static struct DisabledMacroRange *disabled_macro_ranges;
static int ndisabled_macro_ranges;
static int disabled_macro_range_capacity;

static int macro_disabled_here(const char *name, long at)
{
    int i;

    for (i = ndisabled_macro_ranges - 1; i >= 0; --i) {
        if (at >= disabled_macro_ranges[i].start &&
            at < disabled_macro_ranges[i].end &&
            !strcmp(disabled_macro_ranges[i].name, name)) {
            return 1;
        }
    }
    return 0;
}

/* Whether pos lies in text a macro expansion spliced into the source. */
static int pos_in_macro_expansion(long pos)
{
    int i;

    for (i = ndisabled_macro_ranges - 1; i >= 0; --i)
        if (pos >= disabled_macro_ranges[i].start &&
            pos < disabled_macro_ranges[i].end)
            return 1;
    return 0;
}

static void add_disabled_macro_range(long start, long end, const char *name)
{
    struct DisabledMacroRange *range;

    if (!name || !name[0] || end <= start)
        return;

    if (ndisabled_macro_ranges >= disabled_macro_range_capacity) {
        int capacity = disabled_macro_range_capacity
            ? disabled_macro_range_capacity * 2 : 64;
        struct DisabledMacroRange *grown = (struct DisabledMacroRange *)
            xmalloc((size_t)capacity * sizeof(*grown));

        if (ndisabled_macro_ranges > 0)
            memcpy(grown, disabled_macro_ranges,
                   (size_t)ndisabled_macro_ranges * sizeof(*grown));
        free(disabled_macro_ranges);
        disabled_macro_ranges = grown;
        disabled_macro_range_capacity = capacity;
    }

    range = &disabled_macro_ranges[ndisabled_macro_ranges++];
    range->start = start;
    range->end = end;
    strncpy(range->name, name, sizeof(range->name) - 1);
    range->name[sizeof(range->name) - 1] = 0;
}

/* Both disabled_macro_ranges (source-position-keyed, see above) and the
 * push_macro/pop_macro stack are guaranteed empty before compilation ever
 * starts, so a caller that tokenises the file once before real parsing
 * begins (dcc_global_scan.c's whole-file pre-pass) can simply clear them
 * back to that guaranteed-empty state afterward, rather than needing to
 * snapshot and restore their prior contents like the (non-empty-capable)
 * defs table. Position ranges recorded during a pre-pass are meaningless
 * to the real pass regardless of whether `src` gets restored byte-for-byte
 * afterward: expansion lengths differ across independent tokenisations, so
 * the same absolute position can denote different text each time - a stale
 * range left over from the pre-pass can spuriously suppress (or, in
 * principle, fail to suppress) a real macro reference at a position that
 * only accidentally collides with one from the earlier scan. */
void reset_preproc_scan_state(void)
{
    ndisabled_macro_ranges = 0;
    nmacro_push_stack = 0;
}

/* disabled_macro_start/end (see above) are absolute positions into `src`,
 * recorded when some earlier, still-in-progress expansion spliced its
 * replacement text in. Every later splice - including one nested inside
 * that earlier replacement, e.g. `G` expanding inside `#define words
 * G->words`'s own "G->words" output - shifts everything at or after its
 * start point, which silently invalidates any disabled range recorded
 * before it: the range's end no longer lines up with the text it was meant
 * to cover, so a rescan can walk right back onto the protected macro name
 * and expand it again, unbounded (reproduced with a 1-field minimal case:
 * struct S{int a;}; static struct S Gst; #define G (&Gst); #define a G->a;
 * a=1; - OOMs the compiler). Shift every recorded range by this splice's
 * length delta before applying it: ranges entirely at/after the splice
 * move by the full delta, and a range the splice point falls inside grows
 * or shrinks by delta at its end (its start can't be after the splice
 * point - ranges are always recorded for text already scanned, so a new
 * splice can only ever start at or after a standing range's start). */
static void shift_disabled_ranges(long start, long end, long delta)
{
    int i;

    for (i = 0; i < ndisabled_macro_ranges; i++) {
        if (disabled_macro_ranges[i].start >= end) {
            disabled_macro_ranges[i].start += delta;
            disabled_macro_ranges[i].end += delta;
        } else if (disabled_macro_ranges[i].end > start) {
            disabled_macro_ranges[i].end += delta;
        }
    }
}

void replace_source_range(long start, long end, const char *text)
{
    long n;
    long rest;
    char *nsrc;

    if (start < 0) start = 0;
    if (end < start) end = start;
    if (end > src_len) end = src_len;

    n = (long)strlen(text);
    shift_disabled_ranges(start, end, n - (end - start));
    rest = src_len - end;
    nsrc = (char *)xmalloc((size_t)(start + n + rest + 1));
    memcpy(nsrc, src, (size_t)start);
    memcpy(nsrc + start, text, (size_t)n);
    memcpy(nsrc + start + n, src + end, (size_t)rest);
    nsrc[start + n + rest] = 0;
    /* Each splice copies the whole buffer; keeping the old copies made
     * memory quadratic in the number of expansions. */
    free(src);
    src = nsrc;
    src_len = start + n + rest;
    g_src_generation++;
    g_lex.posi = start;
}

/* A function-like invocation that starts inside an earlier expansion but
 * reads its arguments from past that expansion's end has finished rescanning
 * it: `CAT(A,B)(x)` with `#define AB(x) CAT(x,y)` must expand the CAT that
 * AB produces. End each such range where the invocation starts, so it does
 * not stretch over the new replacement. */
static void end_disabled_ranges_before_call(long start, long end)
{
    int i;

    for (i = 0; i < ndisabled_macro_ranges; i++)
        if (disabled_macro_ranges[i].start <= start &&
            disabled_macro_ranges[i].end > start &&
            disabled_macro_ranges[i].end < end)
            disabled_macro_ranges[i].end = start;
}

/* text with its own newlines made spaces, followed by one newline for each
 * newline in src[start, end), in a buffer the caller frees. The replacement
 * of a call must span exactly the lines the call did: one whose arguments
 * cross lines would otherwise put every later line early, and a multi-line
 * argument the body uses twice would put them late. */
static char *with_call_newlines(const char *text, long start, long end)
{
    long newlines = 0;
    long i;
    size_t n = strlen(text);
    char *out;

    for (i = start; i < end && i < src_len; ++i)
        if (src[i] == '\n')
            ++newlines;
    out = (char *)xmalloc(n + (size_t)newlines + 1);
    for (i = 0; i < (long)n; ++i)
        out[i] = text[i] == '\n' ? ' ' : text[i];
    memset(out + n, '\n', (size_t)newlines);
    out[n + (size_t)newlines] = 0;
    return out;
}

static void replace_source_range_disabled(long start, long end, const char *text, const char *macro_name)
{
    long n;

    n = (long)strlen(text);
    replace_source_range(start, end, text);
    add_disabled_macro_range(start, start + n, macro_name);
}

void trim_arg(char *s)
{
    int i;
    int j;
    int n;

    i = 0;
    while (s[i] && isspace((unsigned char)s[i]))
        i++;

    if (i > 0) {
        j = 0;
        while (s[i])
            s[j++] = s[i++];
        s[j] = 0;
    }

    n = (int)strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) {
        s[n - 1] = 0;
        n--;
    }
}

void strip_macro_replacement_comments(char *s)
{
    int i;
    int o;
    int quote;
    int c;

    /*
     * #define replacement text ends at newline, but comments are replaced by
     * whitespace before macro replacement is stored.  Do not strip comment
     * markers that occur inside string or character literals.
     */
    i = 0;
    o = 0;
    quote = 0;

    while (s[i]) {
        c = (unsigned char)s[i];

        if (quote) {
            s[o++] = s[i++];
            if (c == '\\' && s[i]) {
                s[o++] = s[i++];
                continue;
            }
            if (c == quote)
                quote = 0;
            continue;
        }

        if (c == '"' || c == '\'') {
            quote = c;
            s[o++] = s[i++];
            continue;
        }

        if (c == '/' && s[i + 1] == '*') {
            i += 2;
            while (s[i] && !(s[i] == '*' && s[i + 1] == '/'))
                i++;
            if (s[i])
                i += 2;
            if (o > 0 && !isspace((unsigned char)s[o - 1]))
                s[o++] = ' ';
            continue;
        }

        if (c == '/' && s[i + 1] == '/') {
            if (o > 0 && !isspace((unsigned char)s[o - 1]))
                s[o++] = ' ';
            break;
        }

        s[o++] = s[i++];
    }

    s[o] = 0;
    trim_arg(s);
}

int macro_call_args_too_many;
int macro_call_arg_overflow;
static int macro_call_unterminated;   /* the last call read ran out of text */

/* A macro call that is diagnosed is replaced by 0, and a probe parse, which
 * suppresses diagnostics, may be the only pass to see it: report it even
 * there, once per call. A probe that restores the source text would show
 * the same call to the real pass, at the same place. */
static void pp_report_rewritten_call(const char *msg)
{
    static long reported_pos[64];
    static int reported_line[64];
    static int nreported;
    int saved = asm_suppress_depth;
    int i;

    for (i = 0; i < nreported; ++i)
        if (reported_pos[i] == g_lex.tok_start_pos && reported_line[i] == g_lex.tok_line)
            return;
    if (nreported < 64) {
        reported_pos[nreported] = g_lex.tok_start_pos;
        reported_line[nreported++] = g_lex.tok_line;
    }
    asm_suppress_depth = 0;
    error_here(msg);
    asm_suppress_depth = saved;
}

/* Whether a call that supplied *nargs arguments fits macro di. `F()` gives a
 * one-parameter macro one empty argument, so it counts as one. */
int macro_call_arity_matches(int di, int *nargs)
{
    if (*nargs == defs[di].nargs)
        return 1;
    if (*nargs == 0 && defs[di].nargs == 1) {
        *nargs = 1;
        return 1;
    }
    return 0;
}

static void append_macro_call_arg_char(char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], int ai, int *ap, int c)
{
    if (*ap < MAX_MACRO_ARG_LEN - 1)
        args[ai][(*ap)++] = (char)c;
    else
        macro_call_arg_overflow = 1;
}

int read_macro_call_args(char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], int *nargs, int variadic_named_count)
{
    int c;
    int depth;
    int ai;
    int ap;

    macro_call_unterminated = 0;
    while (isspace((unsigned char)peekc()))
        getc_src();

    if (peekc() != '(')
        return 0;

    getc_src();
    ai = 0;
    ap = 0;
    depth = 0;
    macro_call_args_too_many = 0;
    macro_call_arg_overflow = 0;
    macro_call_unterminated = 1;
    memset(args, 0, MAX_MACRO_ARGS * MAX_MACRO_ARG_LEN);

    for (;;) {
        c = getc_src();
        if (c == 0)
            return 0;

        if (c == '"') {
            append_macro_call_arg_char(args, ai, &ap, c);
            while ((c = getc_src()) != 0) {
                append_macro_call_arg_char(args, ai, &ap, c);
                if (c == '\\') {
                    c = getc_src();
                    if (c == 0) return 0;
                    append_macro_call_arg_char(args, ai, &ap, c);
                } else if (c == '"') {
                    break;
                }
            }
            continue;
        }

        if (c == '\'') {
            append_macro_call_arg_char(args, ai, &ap, c);
            while ((c = getc_src()) != 0) {
                append_macro_call_arg_char(args, ai, &ap, c);
                if (c == '\\') {
                    c = getc_src();
                    if (c == 0) return 0;
                    append_macro_call_arg_char(args, ai, &ap, c);
                } else if (c == '\'') {
                    break;
                }
            }
            continue;
        }

        if (c == '(' || c == '[' || c == '{') {
            depth++;
            append_macro_call_arg_char(args, ai, &ap, c);
            continue;
        }

        if (c == ')' && depth == 0) {
            args[ai][ap] = 0;
            trim_arg(args[ai]);
            ai++;
            break;
        }

        if (c == ')' || c == ']' || c == '}') {
            depth--;
            append_macro_call_arg_char(args, ai, &ap, c);
            continue;
        }

        if (c == ',' && depth == 0) {
            if (variadic_named_count >= 0 && ai >= variadic_named_count) {
                /* Inside the variadic tail: this comma belongs to the
                 * __VA_ARGS__ text itself, not an argument separator. */
                append_macro_call_arg_char(args, ai, &ap, c);
                continue;
            }
            args[ai][ap] = 0;
            trim_arg(args[ai]);
            ai++;
            if (ai >= MAX_MACRO_ARGS) {
                macro_call_args_too_many = 1;
                while ((c = getc_src()) != 0) {
                    if (c == '(' || c == '[' || c == '{')
                        depth++;
                    else if (c == ')' && depth == 0)
                        break;
                    else if ((c == ')' || c == ']' || c == '}') && depth > 0)
                        depth--;
                }
                macro_call_unterminated = c == 0;
                *nargs = ai + 1;
                return c != 0;
            }
            ap = 0;
            continue;
        }

        append_macro_call_arg_char(args, ai, &ap, c);
    }
    macro_call_unterminated = 0;

    if (variadic_named_count < 0 && ai == 1 && args[0][0] == 0)
        ai = 0;

    /* A variadic macro always has an argument slot for __VA_ARGS__, even
     * when the call supplies none beyond the named parameters. See the
     * matching comment in read_macro_call_args_text. */
    if (variadic_named_count >= 0 && ai == variadic_named_count)
        ai++;

    *nargs = ai;
    return 1;
}


void append_macro_string_literal(const char *arg, char *out, int *oip, int outsz)
{
    int oi;
    const char *p;
    int last_space;

    oi = oip[0];
    if (oi < outsz - 1)
        out[oi++] = '"';

    p = arg;
    while (*p && isspace((unsigned char)*p))
        p++;

    last_space = 0;
    while (*p && oi < outsz - 1) {
        unsigned char c;

        c = (unsigned char)*p++;

        if (isspace(c)) {
            last_space = 1;
            continue;
        }

        if (last_space) {
            if (oi < outsz - 1)
                out[oi++] = ' ';
            last_space = 0;
        }

        if (c == '"' || c == '\\') {
            if (oi < outsz - 1)
                out[oi++] = '\\';
            if (oi < outsz - 1)
                out[oi++] = (char)c;
        } else if (c == '\n' || c == '\r') {
            if (oi < outsz - 1)
                out[oi++] = ' ';
        } else {
            out[oi++] = (char)c;
        }
    }

    if (oi < outsz - 1)
        out[oi++] = '"';

    oip[0] = oi;
}

int macro_param_index(int di, const char *ident)
{
    int j;
    for (j = 0; j < defs[di].nargs; ++j) {
        if (!strcmp(ident, defs[di].params[j]))
            return j;
    }
    return -1;
}


void expand_function_macro(int di, char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], char *out, int outsz);

/* variadic_named_count: -1 for an ordinary macro (every top-level comma
 * starts a new argument, as before); for a variadic macro, the count of
 * named (non "...") parameters. Once that many arguments have been
 * collected, further top-level commas stop splitting and are kept as
 * literal text in the final slot instead, so `FOO(a, b, c)` bound to
 * `#define FOO(x, ...)` yields args = { "a", "b, c" } - the source's own
 * comma/space formatting flows through unchanged since nothing is
 * synthesized here, matching how the C99 __VA_ARGS__ argument reads. */
int read_macro_call_args_text(const char **pp, char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], int *nargs,
                                     int variadic_named_count)
{
    const char *p;
    int c;
    int depth;
    int ai;
    int ap;

    p = *pp;
    while (*p && isspace((unsigned char)*p))
        p++;

    if (*p != '(')
        return 0;

    p++;
    ai = 0;
    ap = 0;
    depth = 0;
    macro_call_arg_overflow = 0;
    memset(args, 0, MAX_MACRO_ARGS * MAX_MACRO_ARG_LEN);

    for (;;) {
        c = (unsigned char)*p++;
        if (c == 0)
            return 0;

        if (c == '"') {
            append_macro_call_arg_char(args, ai, &ap, c);
            while ((c = (unsigned char)*p++) != 0) {
                append_macro_call_arg_char(args, ai, &ap, c);
                if (c == '\\') {
                    c = (unsigned char)*p++;
                    if (c == 0) return 0;
                    append_macro_call_arg_char(args, ai, &ap, c);
                } else if (c == '"') {
                    break;
                }
            }
            continue;
        }

        if (c == '\'') {
            append_macro_call_arg_char(args, ai, &ap, c);
            while ((c = (unsigned char)*p++) != 0) {
                append_macro_call_arg_char(args, ai, &ap, c);
                if (c == '\\') {
                    c = (unsigned char)*p++;
                    if (c == 0) return 0;
                    append_macro_call_arg_char(args, ai, &ap, c);
                } else if (c == '\'') {
                    break;
                }
            }
            continue;
        }

        if (c == '(' || c == '[' || c == '{') {
            depth++;
            append_macro_call_arg_char(args, ai, &ap, c);
            continue;
        }

        if (c == ')' && depth == 0) {
            args[ai][ap] = 0;
            trim_arg(args[ai]);
            ai++;
            break;
        }

        if (c == ')' || c == ']' || c == '}') {
            depth--;
            append_macro_call_arg_char(args, ai, &ap, c);
            continue;
        }

        if (c == ',' && depth == 0) {
            if (variadic_named_count >= 0 && ai >= variadic_named_count) {
                /* Inside the variadic tail: this comma belongs to the
                 * __VA_ARGS__ text itself, not an argument separator. */
                append_macro_call_arg_char(args, ai, &ap, c);
                continue;
            }
            args[ai][ap] = 0;
            trim_arg(args[ai]);
            ai++;
            if (ai >= MAX_MACRO_ARGS) {
                while ((c = (unsigned char)*p++) != 0) {
                    if (c == '(')
                        depth++;
                    else if (c == ')' && depth-- == 0)
                        break;
                }
                if (c == 0)
                    return 0;
                *nargs = ai + 1;
                *pp = p;
                return 1;
            }
            ap = 0;
            continue;
        }

        append_macro_call_arg_char(args, ai, &ap, c);
    }

    if (variadic_named_count < 0 && ai == 1 && args[0][0] == 0)
        ai = 0;

    /* A variadic macro always has an argument slot for __VA_ARGS__, even
     * when the call supplies none beyond the named parameters (e.g.
     * `ZERO_1_VAR(1)` against `#define ZERO_1_VAR(A, ...)`). In that case
     * the loop above only ever finalised the named slots, so args[ai] is
     * still exactly as the memset at the top of this function left it -
     * "" - and just needs to be counted in. */
    if (variadic_named_count >= 0 && ai == variadic_named_count)
        ai++;

    *nargs = ai;
    *pp = p;
    return 1;
}

/* Copy one string/character preprocessing token without interpreting any
 * identifier-looking text inside it.  The L prefix is part of a wide literal
 * token, so a macro parameter named L must not match it. */
static int append_macro_quoted_token(const char **pp, char *out, int *oip,
                                     int outsz)
{
    const char *p;
    int oi;
    int quote;

    p = *pp;
    oi = *oip;
    if (p[0] == 'L' && (p[1] == '\'' || p[1] == '"')) {
        if (oi < outsz - 1)
            out[oi++] = *p;
        p++;
    } else if (*p != '\'' && *p != '"') {
        return 0;
    }

    quote = (unsigned char)*p;
    if (oi < outsz - 1)
        out[oi++] = *p++;
    while (*p && oi < outsz - 1) {
        out[oi++] = *p;
        if (*p == '\\' && p[1] && oi < outsz - 1) {
            p++;
            out[oi++] = *p++;
            continue;
        }
        if ((unsigned char)*p++ == quote)
            break;
    }

    *pp = p;
    *oip = oi;
    return 1;
}

/* A pp-number is one token even when it is not a valid C numeric literal. */
static int append_macro_number_token(const char **pp, char *out, int *oip,
                                     int outsz)
{
    const char *p;
    int oi;
    int prev;

    p = *pp;
    if (!isdigit((unsigned char)*p) &&
        !(p[0] == '.' && isdigit((unsigned char)p[1])))
        return 0;

    oi = *oip;
    prev = 0;
    while (*p && oi < outsz - 1) {
        int c;
        c = (unsigned char)*p;
        if (!is_ident_char(c) && c != '.' &&
            !((c == '+' || c == '-') &&
              (prev == 'e' || prev == 'E' || prev == 'p' || prev == 'P')))
            break;
        out[oi++] = *p++;
        prev = c;
    }
    *pp = p;
    *oip = oi;
    return 1;
}

/* The macros whose replacement macro_expand_argument_text is rescanning. A
 * macro is not expanded again inside its own replacement (C99 6.10.3.4p2):
 * `#define f(x) (f(x)+1)` makes f(f(3)) into (f((f(3)+1))+1). */
static int arg_rescan_macros[16];
static int narg_rescan_macros;

static int macro_rescanning(int di)
{
    int i;

    for (i = 0; i < narg_rescan_macros; ++i)
        if (arg_rescan_macros[i] == di)
            return 1;
    return 0;
}

void macro_expand_argument_text(const char *in, char *out, int outsz, int depth)
{
    int oi;
    const char *p;

    if (depth > 8) {
        size_t n = strlen(in);
        if (n >= (size_t)outsz) n = (size_t)outsz - 1;
        memcpy(out, in, n);
        out[n] = '\0';
        return;
    }

    oi = 0;
    p = in;
    while (*p && oi < outsz - 1) {
        if (append_macro_quoted_token(&p, out, &oi, outsz))
            continue;
        if (append_macro_number_token(&p, out, &oi, outsz))
            continue;

        if (is_ident_start((unsigned char)*p)) {
            char ident[64];
            int ii;
            int di;

            ii = 0;
            while (is_ident_char((unsigned char)*p) && ii < 63)
                ident[ii++] = *p++;
            ident[ii] = 0;

            if (!strcmp(ident, "__LINE__")) {
                char numbuf[32];
                sprintf(numbuf, "%d", g_lex.line_no);
                for (ii = 0; numbuf[ii] && oi < outsz - 1; ++ii)
                    out[oi++] = numbuf[ii];
                continue;
            }
            if (!strcmp(ident, "__FILE__")) {
                char filebuf[320];
                const char *fp0;
                int fj;
                fp0 = g_lex.tok.file[0] ? g_lex.tok.file : (input_name ? input_name : "<input>");
                fj = 0;
                filebuf[fj++] = '"';
                while (*fp0 && fj < (int)sizeof(filebuf) - 2) {
                    if (*fp0 == '\\' || *fp0 == '"')
                        filebuf[fj++] = '\\';
                    filebuf[fj++] = *fp0++;
                }
                filebuf[fj++] = '"';
                filebuf[fj] = 0;
                for (ii = 0; filebuf[ii] && oi < outsz - 1; ++ii)
                    out[oi++] = filebuf[ii];
                continue;
            }

            di = find_define(ident);
            /* Expansion nesting past the stack leaves the name as is. */
            if (di >= 0 &&
                (macro_rescanning(di) ||
                 narg_rescan_macros >= (int)(sizeof(arg_rescan_macros) /
                                             sizeof(arg_rescan_macros[0]))))
                di = -1;
            if (di >= 0) {
                if (defs[di].is_func) {
                    const char *after_ident;
                    char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN];
                    int nargs;

                    after_ident = p;
                    if (read_macro_call_args_text(&after_ident, args, &nargs,
                            defs[di].is_variadic ? defs[di].nargs - 1 : -1)) {
                        char tmp[MAX_MACRO_TEXT];
                        char tmp2[MAX_MACRO_TEXT];
                        if (macro_call_arg_overflow || !macro_call_arity_matches(di, &nargs)) {
                            char msg[160];
                            sprintf(msg, "%s of '%.63s'",
                                    macro_call_arg_overflow
                                        ? "macro argument too long in function-like macro invocation"
                                        : nargs > defs[di].nargs
                                            ? "too many arguments provided to function-like macro invocation"
                                            : "too few arguments provided to function-like macro invocation",
                                    ident);
                            pp_report_rewritten_call(msg);
                            if (oi < outsz - 1)
                                out[oi++] = '0';
                            p = after_ident;
                            continue;
                        }
                        expand_function_macro(di, args, tmp, sizeof(tmp));
                        arg_rescan_macros[narg_rescan_macros++] = di;
                        macro_expand_argument_text(tmp, tmp2, sizeof(tmp2), depth + 1);
                        --narg_rescan_macros;
                        for (ii = 0; tmp2[ii] && oi < outsz - 1; ++ii)
                            out[oi++] = tmp2[ii];
                        p = after_ident;
                        continue;
                    }
                } else {
                    char tmp[MAX_MACRO_TEXT];
                    arg_rescan_macros[narg_rescan_macros++] = di;
                    macro_expand_argument_text(defs[di].value, tmp, sizeof(tmp), depth + 1);
                    --narg_rescan_macros;
                    for (ii = 0; tmp[ii] && oi < outsz - 1; ++ii)
                        out[oi++] = tmp[ii];
                    continue;
                }
            }

            for (ii = 0; ident[ii] && oi < outsz - 1; ++ii)
                out[oi++] = ident[ii];
        } else {
            out[oi++] = *p++;
        }
    }
    out[oi] = 0;
}

void paste_tokens_in_text(char *s)
{
    char tmp[MAX_MACRO_TEXT];
    int i;
    int o;
    int had_placemarker;

    i = 0;
    o = 0;

    while (s[i] && o < (int)sizeof(tmp) - 1) {
        if (s[i] == MACRO_PLACEMARKER) {
            i++;
            continue;
        }

        if (s[i] == '#' && s[i + 1] == '#') {
            while (o > 0 && isspace((unsigned char)tmp[o - 1]))
                --o;
            if (o > 0 && tmp[o - 1] == MACRO_PLACEMARKER)
                --o;
            i += 2;
            while (s[i] && isspace((unsigned char)s[i]))
                ++i;
            had_placemarker = 0;
            if (s[i] == MACRO_PLACEMARKER) {
                had_placemarker = 1;
                i++;
                while (s[i] && isspace((unsigned char)s[i]))
                    ++i;
            }
            if (had_placemarker && o > 0 && s[i] &&
                !isspace((unsigned char)tmp[o - 1]) &&
                !isspace((unsigned char)s[i]))
                tmp[o++] = ' ';
            continue;
        }

        tmp[o++] = s[i++];
    }

    tmp[o] = 0;
    strcpy(s, tmp);
}

int replacement_param_raw_context(const char *start, const char *param_start, const char *param_end)
{
    const char *p;

    /* Used with # before parameter? */
    p = param_start;
    while (p > start && (p[-1] == ' ' || p[-1] == '\t'))
        --p;
    if (p > start && p[-1] == '#') {
        if (!(p - 1 > start && p[-2] == '#'))
            return 1;
    }

    /* Adjacent to ## before parameter? */
    if (p - 2 >= start && p[-1] == '#' && p[-2] == '#')
        return 1;

    /* Adjacent to ## after parameter? */
    p = param_end;
    while (*p == ' ' || *p == '\t')
        ++p;
    if (p[0] == '#' && p[1] == '#')
        return 1;

    return 0;
}

void expand_function_macro(int di, char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], char *out, int outsz)
{
    const char *v;
    int oi;
    int i;
    int j;
    char ident[64];
    int matched;
    char expanded_args[MAX_MACRO_ARGS][MAX_MACRO_TEXT];

    for (i = 0; i < MAX_MACRO_ARGS; ++i)
        expanded_args[i][0] = 0;
    for (i = 0; i < defs[di].nargs && i < MAX_MACRO_ARGS; ++i)
        macro_expand_argument_text(args[i], expanded_args[i], sizeof(expanded_args[i]), 0);

    v = defs[di].value;
    oi = 0;

    while (*v && oi < outsz - 1) {
        if (append_macro_quoted_token(&v, out, &oi, outsz))
            continue;
        if (append_macro_number_token(&v, out, &oi, outsz))
            continue;

        /*
         * C89 macro stringification:
         *     #define S(x) #x
         *     S(a + b)  ->  "a + b"
         *
         * Stringification uses the raw, unexpanded argument.
         */
        if (*v == '#') {
            const char *q;

            if (v[1] == '#') {
                out[oi++] = *v++;
                out[oi++] = *v++;
                continue;
            }

            q = v + 1;
            while (*q == ' ' || *q == '\t')
                q++;

            if (is_ident_start((unsigned char)*q)) {
                i = 0;
                while (is_ident_char((unsigned char)*q) && i < 63) {
                    ident[i++] = *q;
                    q++;
                }
                ident[i] = 0;

                matched = macro_param_index(di, ident);
                if (matched >= 0) {
                    append_macro_string_literal(args[matched], out, &oi, outsz);
                    v = q;
                    continue;
                }
            }

            out[oi++] = *v++;
            continue;
        }

        if (is_ident_start((unsigned char)*v)) {
            const char *ident_start;
            const char *ident_end;

            ident_start = v;
            i = 0;
            while (is_ident_char((unsigned char)*v) && i < 63) {
                ident[i++] = *v;
                v++;
            }
            ident_end = v;
            ident[i] = 0;

            matched = macro_param_index(di, ident);

            if (matched >= 0) {
                const char *a;
                if (replacement_param_raw_context(defs[di].value, ident_start, ident_end))
                    a = args[matched];
                else
                    a = expanded_args[matched];

                if (*a == 0 && replacement_param_raw_context(defs[di].value, ident_start, ident_end)) {
                    if (oi < outsz - 1)
                        out[oi++] = MACRO_PLACEMARKER;
                } else {
                    while (*a && oi < outsz - 1)
                        out[oi++] = *a++;
                }
            } else {
                for (j = 0; ident[j] && oi < outsz - 1; ++j)
                    out[oi++] = ident[j];
            }
        } else {
            out[oi++] = *v++;
        }
    }

    out[oi] = 0;
    paste_tokens_in_text(out);
}



int macro_value_is_float_literal(const char *s)
{
    const char *p;
    int saw_digit;
    int saw_float;
    int c;

    p = s;
    while (*p && isspace((unsigned char)*p))
        p++;

    if (*p == '+' || *p == '-')
        p++;

    saw_digit = 0;
    saw_float = 0;

    while (isdigit((unsigned char)*p)) {
        saw_digit = 1;
        p++;
    }

    if (*p == '.') {
        saw_float = 1;
        p++;
        while (isdigit((unsigned char)*p)) {
            saw_digit = 1;
            p++;
        }
    }

    if ((*p == 'e' || *p == 'E') && saw_digit) {
        saw_float = 1;
        p++;
        if (*p == '+' || *p == '-')
            p++;
        if (!isdigit((unsigned char)*p))
            return 0;
        while (isdigit((unsigned char)*p))
            p++;
    }

    if (!saw_digit || !saw_float)
        return 0;

    c = (unsigned char)*p;
    if (c == 'f' || c == 'F' || c == 'l' || c == 'L')
        p++;

    while (*p && isspace((unsigned char)*p))
        p++;

    return *p == 0;
}


int macro_number_should_expand_textually(const char *s)
{
    const char *p;
    unsigned long v;
    int saw_digit;
    int is_nondecimal;

    p = s;
    while (*p && isspace((unsigned char)*p))
        p++;

    if (*p == '+' || *p == '-')
        p++;

    saw_digit = 0;
    is_nondecimal = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        is_nondecimal = 1;
        p += 2;
        while (isxdigit((unsigned char)*p)) {
            saw_digit = 1;
            p++;
        }
    } else if (p[0] == '0' && isdigit((unsigned char)p[1])) {
        is_nondecimal = 1; /* octal */
        while (isdigit((unsigned char)*p)) {
            saw_digit = 1;
            p++;
        }
    } else {
        while (isdigit((unsigned char)*p)) {
            saw_digit = 1;
            p++;
        }
    }

    if (!saw_digit)
        return 0;

    /*
     * Any explicit long suffix must remain text so the normal integer
     * literal lexer preserves long type.  Also keep values above 16 bits
     * textual; otherwise define_number_value() truncates object-like numeric
     * macros to the target int width.  That broke LONG_MAX/LONG_MIN.
     *
     * Also expand non-decimal (hex/octal) constants with values in
     * 0x8000..0xFFFF textually so the normal lexer sets g_tok_unsigned_suffix,
     * giving them type 'unsigned int' per C89.  Without this, the fast-path
     * through define_number_value() leaves g_tok_unsigned_suffix unset and
     * the constant is sign-extended to long instead of zero-extended, causing
     * comparisons like (long_var > 0xBDFF) to compare against -16897 instead
     * of 48639.
     */
    if (*p == 'l' || *p == 'L')
        return 1;
    if (*p == 'u' || *p == 'U')
        return 1;

    v = strtoul(s, NULL, 0);
    return v > 0xffffUL || (is_nondecimal && v > 32767UL);
}

static int macro_value_is_integer_literal(const char *s)
{
    char *endp;

    while (*s && isspace((unsigned char)*s))
        s++;

    if (!isdigit((unsigned char)*s) &&
        !((s[0] == '-' || s[0] == '+') && isdigit((unsigned char)s[1])))
        return 0;

    (void)strtoul(s, &endp, 0);

    while (*endp == 'u' || *endp == 'U' || *endp == 'l' || *endp == 'L')
        endp++;

    while (*endp && isspace((unsigned char)*endp))
        endp++;

    return *endp == 0;
}

int define_number_value(const char *name, long *out, int depth)
{
    int di;
    const char *v;
    char nested[64];
    int i;

    if (depth > 16) {
        return 0;
    }

    di = find_define(name);
    if (di < 0) {
        return 0;
    }
    if (defs[di].is_func) {
        return 0;
    }

    v = defs[di].value;

    while (v[0]) {
        if (!isspace((unsigned char)v[0])) {
            break;
        }
        v = v + 1;
    }

    if (macro_value_is_integer_literal(v)) {
        const char *digits = v + (*v == '+' || *v == '-');
        /* Octal aliases must reach the lexer when their spelling determines
         * the type or when their magnitude cannot fit the numeric fast path. */
        if (digits[0] == '0' && isdigit((unsigned char)digits[1]) &&
            macro_number_should_expand_textually(v))
            return 0;
        out[0] = parse_number_string(v);
        return 1;
    }

    if (v[0] == '\'') {
        return parse_charlit_string_value(v, out);
    }

    if (is_ident_start((unsigned char)v[0])) {
        i = 0;
        while (is_ident_char((unsigned char)v[0]) && i < 63) {
            nested[i] = v[0];
            i = i + 1;
            v = v + 1;
        }
        nested[i] = 0;

        while (v[0]) {
            if (!isspace((unsigned char)v[0])) {
                break;
            }
            v = v + 1;
        }

        if (v[0] == 0) {
            return define_number_value(nested, out, depth + 1);
        }
    }

    return 0;
}

/* Snapshot the live lexer cursor. The integer-suffix flags
 * (g_tok_long_suffix/g_tok_unsigned_suffix) are deliberately NOT part of the
 * cursor; callers that need them save/restore those two flags separately. */
LexState lex_save(void)
{
    return g_lex;
}

/* Restore the live lexer cursor from a snapshot. */
void lex_restore(const LexState *s)
{
    g_lex = *s;
}

void next_token(void)
{
    int c, d, i, di;
    long start_line;

    skip_ws_and_comments();
    memset(&g_lex.tok, 0, sizeof(g_lex.tok));

    start_line = g_lex.line_no;
    c = getc_src();
    g_lex.tok_start_pos = g_lex.posi - 1;
    source_location_at(g_lex.tok_start_pos, g_lex.tok.file, sizeof(g_lex.tok.file), &g_lex.tok_line);
    (void)start_line;

    if (!c) {
        g_lex.tok.kind = TOK_EOF;
        strcpy(g_lex.tok.text, "<eof>");
        return;
    }

    if (c == 'L' && peekc() == '\'') {
        getc_src();     /* consume opening quote */
        if (peekc() == '\\') {
            getc_src();
            g_lex.tok.val = read_escape();
        } else {
            g_lex.tok.val = getc_src();
        }
        if (peekc() == '\'') getc_src();
        g_lex.tok.kind = TOK_NUM;
        sprintf(g_lex.tok.text, "%ld", g_lex.tok.val & 0xffffL);
        return;
    }

    if (c == 'L' && peekc() == '"') {
        getc_src();     /* consume opening quote */
        i = 0;
        while (peekc() && peekc() != '"' && i < MAX_TOK_TEXT - 1) {
            if (peekc() == '\\') {
                getc_src();
                g_lex.tok.text[i++] = (char)read_escape();
            } else {
                g_lex.tok.text[i++] = (char)getc_src();
            }
        }
        g_lex.tok.text[i] = 0;
        /* Drain an over-long wide literal up to the closing quote (see the
         * narrow-string case below) so the lexer stays synchronized. */
        if (peekc() && peekc() != '"') {
            error_here("string literal too long");
            while (peekc() && peekc() != '"') {
                if (peekc() == '\\') {
                    getc_src();
                    read_escape();
                } else {
                    getc_src();
                }
            }
        }
        if (peekc() == '"') getc_src();
        g_lex.tok.kind = TOK_WSTR;
        g_lex.tok.text_len = i;
        return;
    }

    if (is_ident_start(c)) {
        i = 0;
        g_lex.tok.text[i++] = (char)c;
        while (is_ident_char(peekc()) && i < MAX_TOK_TEXT - 1)
            g_lex.tok.text[i++] = (char)getc_src();
        g_lex.tok.text[i] = 0;

        if (!strcmp(g_lex.tok.text, "__attribute__")) {
            skip_gnu_attribute();
            next_token();
            return;
        }

        /* C89 predefined macros.  These are handled by the lexer so
         * __FILE__ and __LINE__ reflect the logical source location after
         * include/#line processing. */
        if (!strcmp(g_lex.tok.text, "__DATE__")) {
            g_lex.tok.kind = TOK_STR;
            strncpy(g_lex.tok.text, predefined_date_text, sizeof(g_lex.tok.text) - 1);
            g_lex.tok.text[sizeof(g_lex.tok.text) - 1] = 0;
            g_lex.tok.text_len = (int)strlen(g_lex.tok.text);
            return;
        }
        if (!strcmp(g_lex.tok.text, "__TIME__")) {
            g_lex.tok.kind = TOK_STR;
            strncpy(g_lex.tok.text, predefined_time_text, sizeof(g_lex.tok.text) - 1);
            g_lex.tok.text[sizeof(g_lex.tok.text) - 1] = 0;
            g_lex.tok.text_len = (int)strlen(g_lex.tok.text);
            return;
        }
        if (!strcmp(g_lex.tok.text, "__FILE__")) {
            g_lex.tok.kind = TOK_STR;
            strncpy(g_lex.tok.text, g_lex.tok.file, sizeof(g_lex.tok.text) - 1);
            g_lex.tok.text[sizeof(g_lex.tok.text) - 1] = 0;
            g_lex.tok.text_len = (int)strlen(g_lex.tok.text);
            return;
        }
        if (!strcmp(g_lex.tok.text, "__LINE__")) {
            g_lex.tok.kind = TOK_NUM;
            g_lex.tok.val = g_lex.tok_line;
            sprintf(g_lex.tok.text, "%d", g_lex.tok_line);
            return;
        }
        if (!strcmp(g_lex.tok.text, "__STDC__")) {
            g_lex.tok.kind = TOK_NUM;
            g_lex.tok.val = 1;
            strcpy(g_lex.tok.text, "1");
            return;
        }
        if (!strcmp(g_lex.tok.text, "_Pragma") && find_define("_Pragma") < 0) {
            /* C99 _Pragma("text") is #pragma text: destringize the operand,
             * act on it and drop the operator from the source. */
            char text[512];
            long q = g_lex.posi;
            int ti = 0;

            while (q < src_len && isspace((unsigned char)src[q]))
                q++;
            if (q < src_len && src[q] == '(') {
                q++;
                while (q < src_len && isspace((unsigned char)src[q]))
                    q++;
                if (q < src_len && src[q] == 'L')
                    q++;
                if (q < src_len && src[q] == '"') {
                    q++;
                    while (q < src_len && src[q] != '"' && src[q] != '\n') {
                        if (src[q] == '\\' && q + 1 < src_len &&
                            (src[q + 1] == '"' || src[q + 1] == '\\'))
                            q++;
                        if (ti < (int)sizeof(text) - 1)
                            text[ti++] = src[q];
                        q++;
                    }
                    text[ti] = 0;
                    if (q < src_len && src[q] == '"') {
                        q++;
                        while (q < src_len && isspace((unsigned char)src[q]))
                            q++;
                        if (q < src_len && src[q] == ')') {
                            if (pp_active)
                                handle_pragma_line(text);
                            replace_source_range(g_lex.tok_start_pos, q + 1, " ");
                            next_token();
                            return;
                        }
                    }
                }
            }
            lex_error_at(g_lex.tok_start_pos, "_Pragma takes a parenthesized string literal");
        }

        di = find_define(g_lex.tok.text);
        if (di >= 0 && macro_disabled_here(g_lex.tok.text, g_lex.tok_start_pos))
            di = -1;
        if (di >= 0) {
            long dv;
            const char *rv;
            int ri;

            if (defs[di].is_func) {
                long save_pos;
                char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN];
                int nargs;
                char expbuf[MAX_MACRO_TEXT];

                save_pos = g_lex.posi;
                if (read_macro_call_args(args, &nargs,
                        defs[di].is_variadic ? defs[di].nargs - 1 : -1)) {
                    if (macro_call_arg_overflow) {
                        pp_report_rewritten_call("macro argument too long in function-like macro invocation");
                        {
                            char *text = with_call_newlines("0", g_lex.tok_start_pos, g_lex.posi);

                            replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi,
                                                          text, defs[di].name);
                            free(text);
                        }
                        next_token();
                        return;
                    }
                    if (!macro_call_arity_matches(di, &nargs)) {
                        pp_report_rewritten_call(nargs > defs[di].nargs ?
                                   "too many arguments provided to function-like macro invocation" :
                                   "too few arguments provided to function-like macro invocation");
                        {
                            char *text = with_call_newlines("0", g_lex.tok_start_pos, g_lex.posi);

                            replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi,
                                                          text, defs[di].name);
                            free(text);
                        }
                        next_token();
                        return;
                    }
                    expand_function_macro(di, args, expbuf, sizeof(expbuf));
                    /* The arguments are already expanded, so the rescan of
                     * the result must not expand this macro again: a body
                     * naming its own macro, `#define f(x) (f(x)+1)`, would
                     * otherwise expand forever (C99 6.10.3.4p2). */
                    end_disabled_ranges_before_call(g_lex.tok_start_pos, g_lex.posi);
                    {
                        char *text = with_call_newlines(expbuf, g_lex.tok_start_pos, g_lex.posi);

                        replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi,
                                                      text, defs[di].name);
                        free(text);
                    }
                    next_token();
                    return;
                }
                if (macro_call_unterminated) {
                    char msg[128];
                    sprintf(msg, "unterminated function-like macro invocation of '%.63s'",
                            g_lex.tok.text);
                    lex_error_at(g_lex.tok_start_pos, msg);
                }
                g_lex.posi = save_pos;
                g_lex.tok.kind = TOK_ID;
            } else {
                const char *rv_base;
                rv = defs[di].value;
                while (*rv && isspace((unsigned char)*rv))
                    rv++;
                rv_base = rv;

                if (macro_value_is_float_literal(rv)) {
                    replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi, rv, defs[di].name);
                    next_token();
                    return;
                }

                /* Disabled like the general path: `#define np -1 np`. */
                if (macro_number_should_expand_textually(rv)) {
                    replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi, rv, defs[di].name);
                    next_token();
                    return;
                }

                if (define_number_value(g_lex.tok.text, &dv, 0)) {
                    g_lex.tok.kind = TOK_NUM;
                    g_lex.tok.val = dv;
                    sprintf(g_lex.tok.text, "%ld", dv);
                    /*
                     * This fast path bypasses the normal integer-literal
                     * lexer, so it must re-establish the literal-type flags
                     * itself; otherwise the previous token's L/U suffix leaks
                     * onto this macro value (e.g. `1L << S` where `#define S
                     * 16` would treat 16 as a long).  Classify the C89 decimal
                     * type of the value: int in signed-16-bit range, otherwise
                     * long.
                     */
                    g_tok_long_suffix = 0;
                    g_tok_unsigned_suffix = 0;
                    if (dv > 32767L || dv < -32768L)
                        g_tok_long_suffix = 1;
                    return;
                }

                if (is_ident_start((unsigned char)*rv)) {
                    const char *rv0;
                    rv0 = rv;
                    ri = 0;
                    while (is_ident_char((unsigned char)*rv) && ri < 63) {
                        rv++;
                        ri++;
                    }
                    while (*rv && isspace((unsigned char)*rv))
                        rv++;
                    if (*rv == 0) {
                        /*
                         * Expand object-like aliases textually too.  This lets
                         * chained macros and keyword-like macros go back through
                         * the normal lexer instead of becoming a dead identifier.
                         */
                        replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi, rv0, defs[di].name);
                        next_token();
                        return;
                    }
                }

                /*
                 * General object-like macro replacement.  Older dcc only
                 * handled numeric macros and single identifiers, so macros such
                 * as:
                 *
                 *     #define BUF_SIZE ( sizeof( buf ) )
                 *     #define FLAG     ( O_CREAT | O_RDWR )
                 *
                 * were left as undefined identifiers.  Reinsert the replacement
                 * text and lex it normally.
                 */
                replace_source_range_disabled(g_lex.tok_start_pos, g_lex.posi, rv_base, defs[di].name);
                next_token();
                return;
            }
        } else {
            g_lex.tok.kind = keyword_kind(g_lex.tok.text);
        }
        return;
    }

    if (isdigit(c)) {
        unsigned long v;
        int non_decimal_literal;
        v = 0;
        non_decimal_literal = 0;
        if (c == '0' && (peekc() == 'x' || peekc() == 'X')) {
            non_decimal_literal = 1;
            getc_src();
            while (isxdigit(peekc())) {
                c = getc_src();
                v *= 16UL;
                if (c >= '0' && c <= '9') v += (unsigned long)(c - '0');
                else if (c >= 'a' && c <= 'f') v += (unsigned long)(c - 'a' + 10);
                else v += (unsigned long)(c - 'A' + 10);
                v &= 0xffffffffUL;
            }
        } else {
            unsigned long octal = 0;
            int octal_digits = c == '0';
            int saw_float;
            v = (unsigned long)(c - '0');
            while (isdigit(peekc())) {
                int digit = getc_src() - '0';
                v = v * 10UL + (unsigned long)digit;
                v &= 0xffffffffUL;
                if (octal_digits && digit < 8)
                    octal = (octal * 8UL + (unsigned long)digit) & 0xffffffffUL;
                else
                    octal_digits = 0;
            }

            saw_float = 0;
            if (peekc() == '.') {
                saw_float = 1;
                while (peekc() == '.' || isdigit(peekc())) getc_src();
            }
            if (peekc() == 'e' || peekc() == 'E') {
                saw_float = 1;
                getc_src();
                if (peekc() == '+' || peekc() == '-') getc_src();
                while (isdigit(peekc())) getc_src();
            }
            if (saw_float) {
                int flen;
                while (peekc() == 'f' || peekc() == 'F' ||
                       peekc() == 'l' || peekc() == 'L')
                    getc_src();
                g_lex.tok.kind = TOK_FLOATLIT;
                flen = (int)(g_lex.posi - g_lex.tok_start_pos);
                if (flen >= MAX_TOK_TEXT) flen = MAX_TOK_TEXT - 1;
                memcpy(g_lex.tok.text, src + g_lex.tok_start_pos, (size_t)flen);
                g_lex.tok.text[flen] = 0;
                g_lex.tok.val = (long)(parse_float_literal_bits(g_lex.tok.text) & 0xffffffffUL);
                return;
            }
            if (octal_digits) {
                non_decimal_literal = 1;
                v = octal;
            }
        }

        g_tok_long_suffix = 0;
        g_tok_unsigned_suffix = 0;
        while (peekc() == 'u' || peekc() == 'U' ||
               peekc() == 'l' || peekc() == 'L') {
            int c2 = getc_src();
            if (c2 == 'l' || c2 == 'L') g_tok_long_suffix = 1;
            if (c2 == 'u' || c2 == 'U') g_tok_unsigned_suffix = 1;
        }

        /*
         * With DCC's 16-bit int, unsuffixed hexadecimal/octal constants use
         * the C89 non-decimal sequence: int, unsigned int, long, unsigned long.
         * Thus 0xffff is unsigned int, not signed int, and must zero-extend
         * when assigned to uint32_t/unsigned long.
         *
         * Decimal 65535 is still long, because decimal constants do not try
         * unsigned int before long in C89.
         */
        /* Choose the target C89 integer literal type.  DCC has 16-bit int
         * and 32-bit long.  Keep only two flags because the rest of the
         * compiler represents literal type as TYPE_INT/TYPE_LONG plus
         * TYPE_UNSIGNED.
         *
         * Unsuffixed decimal:     int, long, unsigned long
         * Unsuffixed hex/octal:   int, unsigned int, long, unsigned long
         * U suffix:               unsigned int, unsigned long
         * L suffix:               long, unsigned long
         * UL/LU suffix:           unsigned long
         */
        if (g_tok_unsigned_suffix) {
            if (g_tok_long_suffix || v > 0xffffUL)
                g_tok_long_suffix = 1;
        } else if (g_tok_long_suffix) {
            if (v > 0x7fffffffUL)
                g_tok_unsigned_suffix = 1;
        } else if (non_decimal_literal) {
            if (v <= 32767UL) {
                /* int */
            } else if (v <= 0xffffUL) {
                g_tok_unsigned_suffix = 1;
            } else if (v <= 0x7fffffffUL) {
                g_tok_long_suffix = 1;
            } else {
                g_tok_long_suffix = 1;
                g_tok_unsigned_suffix = 1;
            }
        } else {
            if (v <= 32767UL) {
                /* int */
            } else if (v <= 0x7fffffffUL) {
                g_tok_long_suffix = 1;
            } else {
                g_tok_long_suffix = 1;
                g_tok_unsigned_suffix = 1;
            }
        }

        g_lex.tok.kind = TOK_NUM;
        g_lex.tok.val = (long)(v & 0xffffffffUL);
        {
            int flen;
            flen = (int)(g_lex.posi - g_lex.tok_start_pos);
            if (flen >= MAX_TOK_TEXT) flen = MAX_TOK_TEXT - 1;
            memcpy(g_lex.tok.text, src + g_lex.tok_start_pos, (size_t)flen);
            g_lex.tok.text[flen] = 0;
        }
        return;
    }

    if (c == '"') {
        i = 0;
        while (peekc() && peekc() != '"' && peekc() != '\n' && i < MAX_TOK_TEXT - 1) {
            if (peekc() == '\\') {
                getc_src();
                g_lex.tok.text[i++] = (char)read_escape();
            } else {
                g_lex.tok.text[i++] = (char)getc_src();
            }
        }
        g_lex.tok.text[i] = 0;
        /*
         * Over-long literal: drain the remainder up to the closing quote so
         * the lexer stays in sync.  Previously the scan stopped here, leaving
         * the unread tail (including the closing ") to be relexed as stray
         * tokens, which silently derailed the parser instead of diagnosing.
         */
        if (peekc() && peekc() != '"' && peekc() != '\n') {
            error_here("string literal too long");
            while (peekc() && peekc() != '"' && peekc() != '\n') {
                if (peekc() == '\\') {
                    getc_src();
                    read_escape();
                } else {
                    getc_src();
                }
            }
        }
        if (peekc() == '"')
            getc_src();
        else
            lex_error_at(g_lex.tok_start_pos, "unterminated string literal");
        g_lex.tok.kind = TOK_STR;
        g_lex.tok.text_len = i;
        return;
    }

    if (c == '\'') {
        long close = g_lex.posi;

        /* No closing quote on the line: `return ' ;`. */
        while (close < src_len && src[close] != '\n' && src[close] != '\'')
            close += src[close] == '\\' ? 2 : 1;
        if (close >= src_len || src[close] != '\'')
            lex_error_at(g_lex.tok_start_pos, "unterminated character constant");
        if (peekc() == '\\') {
            getc_src();
            g_lex.tok.val = read_escape();
        } else {
            g_lex.tok.val = getc_src();
        }
        /* char is signed, so '\377' and '\xff' are -1 outside #if. */
        g_lex.tok.val = (signed char)g_lex.tok.val;
        if (peekc() == '\'') getc_src();
        g_lex.tok.kind = TOK_CHARLIT;
        strcpy(g_lex.tok.text, "charlit");
        return;
    }

    d = peekc();

    if (c == '.' && d == '.' && g_lex.posi + 1 < src_len && src[g_lex.posi + 1] == '.') {
        getc_src();
        getc_src();
        g_lex.tok.kind = TOK_ELLIPSIS;
        strcpy(g_lex.tok.text, "...");
        return;
    }

    if (c == '.' && isdigit((unsigned char)d)) {
        int flen;
        while (isdigit(peekc())) getc_src();
        if (peekc() == 'e' || peekc() == 'E') {
            getc_src();
            if (peekc() == '+' || peekc() == '-') getc_src();
            while (isdigit(peekc())) getc_src();
        }
        while (peekc() == 'f' || peekc() == 'F' ||
               peekc() == 'l' || peekc() == 'L')
            getc_src();
        g_lex.tok.kind = TOK_FLOATLIT;
        flen = (int)(g_lex.posi - g_lex.tok_start_pos);
        if (flen >= MAX_TOK_TEXT) flen = MAX_TOK_TEXT - 1;
        memcpy(g_lex.tok.text, src + g_lex.tok_start_pos, (size_t)flen);
        g_lex.tok.text[flen] = 0;
        g_lex.tok.val = (long)(parse_float_literal_bits(g_lex.tok.text) & 0xffffffffUL);
        return;
    }

    if (c == '=') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_EQ; strcpy(g_lex.tok.text, "=="); return; }
    } else if (c == '!') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_NE; strcpy(g_lex.tok.text, "!="); return; }
    } else if (c == '<') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_LE; strcpy(g_lex.tok.text, "<="); return; }
        if (d == '<') { getc_src(); if (peekc() == '=') { getc_src(); g_lex.tok.kind = TOK_SHLEQ; strcpy(g_lex.tok.text, "<<="); return; } g_lex.tok.kind = TOK_SHL; strcpy(g_lex.tok.text, "<<"); return; }
        if (d == '%') { getc_src(); g_lex.tok.kind = '{'; strcpy(g_lex.tok.text, "<%"); return; }
        if (d == ':') { getc_src(); g_lex.tok.kind = '['; strcpy(g_lex.tok.text, "<:"); return; }
    } else if (c == '>') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_GE; strcpy(g_lex.tok.text, ">="); return; }
        if (d == '>') { getc_src(); if (peekc() == '=') { getc_src(); g_lex.tok.kind = TOK_SHREQ; strcpy(g_lex.tok.text, ">>="); return; } g_lex.tok.kind = TOK_SHR; strcpy(g_lex.tok.text, ">>"); return; }
    } else if (c == '&') {
        if (d == '&') { getc_src(); g_lex.tok.kind = TOK_ANDAND; strcpy(g_lex.tok.text, "&&"); return; }
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_ANDEQ; strcpy(g_lex.tok.text, "&="); return; }
    } else if (c == '|') {
        if (d == '|') { getc_src(); g_lex.tok.kind = TOK_OROR; strcpy(g_lex.tok.text, "||"); return; }
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_OREQ; strcpy(g_lex.tok.text, "|="); return; }
    } else if (c == '+') {
        if (d == '+') { getc_src(); g_lex.tok.kind = TOK_INC; strcpy(g_lex.tok.text, "++"); return; }
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_ADDEQ; strcpy(g_lex.tok.text, "+="); return; }
    } else if (c == '-') {
        if (d == '-') { getc_src(); g_lex.tok.kind = TOK_DEC; strcpy(g_lex.tok.text, "--"); return; }
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_SUBEQ; strcpy(g_lex.tok.text, "-="); return; }
        if (d == '>') { getc_src(); g_lex.tok.kind = TOK_ARROW; strcpy(g_lex.tok.text, "->"); return; }
    } else if (c == '*') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_MULEQ; strcpy(g_lex.tok.text, "*="); return; }
    } else if (c == '/') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_DIVEQ; strcpy(g_lex.tok.text, "/="); return; }
    } else if (c == '%') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_MODEQ; strcpy(g_lex.tok.text, "%="); return; }
        if (d == '>') { getc_src(); g_lex.tok.kind = '}'; strcpy(g_lex.tok.text, "%>"); return; }
    } else if (c == ':') {
        if (d == '>') { getc_src(); g_lex.tok.kind = ']'; strcpy(g_lex.tok.text, ":>"); return; }
    } else if (c == '^') {
        if (d == '=') { getc_src(); g_lex.tok.kind = TOK_XOREQ; strcpy(g_lex.tok.text, "^="); return; }
    }

    g_lex.tok.kind = c;
    g_lex.tok.text[0] = (char)c;
    g_lex.tok.text[1] = 0;
}

int accept(int k)
{
    if (g_lex.tok.kind == k) {
        next_token();
        return 1;
    }
    return 0;
}

static const char *expected_token_name(int k, char *buf)
{
    switch (k) {
        case TOK_EOF:      return "end of file";
        case TOK_ID:       return "identifier";
        case TOK_NUM:      return "number";
        case TOK_STR:      return "string literal";
        case TOK_CHARLIT:  return "character constant";
        case TOK_INT:      return "int";
        case TOK_CHAR:     return "char";
        case TOK_VOID:     return "void";
        case TOK_UNSIGNED: return "unsigned";
        case TOK_SIGNED:   return "signed";
        case TOK_EXTERN:   return "extern";
        case TOK_STATIC:   return "static";
        case TOK_CONST:    return "const";
        case TOK_IF:       return "if";
        case TOK_ELSE:     return "else";
        case TOK_WHILE:    return "while";
        case TOK_FOR:      return "for";
        case TOK_RETURN:   return "return";
        case TOK_BREAK:    return "break";
        case TOK_CONTINUE: return "continue";
        case TOK_SIZEOF:   return "sizeof";
        case TOK_TYPEDEF:  return "typedef";
        case TOK_STRUCT:   return "struct";
        case TOK_UNION:    return "union";
        case TOK_ENUM:     return "enum";
        case TOK_SWITCH:   return "switch";
        case TOK_CASE:     return "case";
        case TOK_DEFAULT:  return "default";
        case TOK_LONG:     return "long";
        case TOK_FLOAT:    return "float";
        case TOK_BOOL:     return "_Bool";
        case TOK_STATIC_ASSERT: return "_Static_assert";
        case TOK_NORETURN: return "_Noreturn";
        case TOK_EQ:       return "==";
        case TOK_NE:       return "!=";
        case TOK_LE:       return "<=";
        case TOK_GE:       return ">=";
        case TOK_ANDAND:   return "&&";
        case TOK_OROR:     return "||";
        case TOK_SHL:      return "<<";
        case TOK_SHR:      return ">>";
        case TOK_INC:      return "++";
        case TOK_DEC:      return "--";
        case TOK_ARROW:    return "->";
        case TOK_ELLIPSIS: return "...";
        default:
            if (k > 0 && k < 128 && isprint((unsigned char)k)) {
                sprintf(buf, "'%c'", k);
                return buf;
            }
            sprintf(buf, "token %d", k);
            return buf;
    }
}

void expect(int k)
{
    if (g_lex.tok.kind != k) {
        char namebuf[32];
        char msg[80];

        sprintf(msg, "expected %s", expected_token_name(k, namebuf));
        error_here(msg);
        return;
    }
    next_token();
}
