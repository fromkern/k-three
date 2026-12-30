/*
 * k3cc - Minimal C-subset compiler for K-Three balanced ternary architecture.
 *
 * Compiles a subset of C into K-Three assembly (.s).
 *
 * Supported language features:
 *   - Types: int (27-trit balanced ternary word [-3812798742493..+3812798742493])
 *     Object sizes are word units: sizeof(int), sizeof(char), sizeof(pointer)=1.
 *     Packed nine-trit trytes are separate from ordinary scalar storage.
 *     Character values use nine trits; ordinary scalar storage stays one word.
 *   - Variables: global variables and local variables
 *   - Functions: arguments, return values, recursion (r0/r1/r2/r4 + stack arguments 5..16, r6=link, r7=stack)
 *   - Control flow: if / else, while, for, return
 *   - Expressions: +, -, *, <, >, ==, !=, <=, >=, =, variable access, integer literals
 *   - Builtins: print(x), putc(c), halt() via K-Three syscalls
 *
 * Zero external libraries, strict C11.
 */

#define _POSIX_C_SOURCE 200809L
#include "../core/image.h"
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* libc tmpfile() need not honor TMPDIR. Explicit host scratch placement must
 * cover both whole-output and nested function/expression staging. mkstemp
 * creates a private file; successful setup unlinks it before any staged writes. */
static FILE *compiler_temporary_file(void)
{
    const char *directory=getenv("TMPDIR");
    if(!directory || !*directory) return tmpfile();
    size_t length=strlen(directory);
    if(length>SIZE_MAX-32) { errno=ENAMETOOLONG;return NULL; }
    char *path=malloc(length+32);
    if(!path) return NULL;
    snprintf(path,length+32,"%s%sk3cc-XXXXXX",directory,directory[length-1]=='/' ? "" : "/");
    int fd=mkstemp(path);
    if(fd<0) { int saved=errno;free(path);errno=saved;return NULL; }
    if(unlink(path)) { int saved=errno;close(fd);free(path);errno=saved;return NULL; }
    free(path);
    FILE *file=fdopen(fd,"w+b");
    if(!file) { int saved=errno;close(fd);errno=saved; }
    return file;
}

#define MAX_TOKENS 65536 /* real kernel macro expansions; bounded host resource */
#define MAX_VARS 256
#define MAX_GLOBALS 2048
#define MAX_FUNCS 64
#define MAX_IDENT 96 /* Includes kernel-only enum names such as ethtool substates. */
#define K3_PLAIN_IDENT 64
#define MAX_FUNCTIONS 1024
#define MAX_ARGS 16 /* r0/r1/r2/r4, followed by native stack words */
#define K3_MAX_WORDS 6561 /* aggregate/initializer resource cap, not an address limit */
#define K3_STATIC_LAYOUT_WORDS 531441 /* per-type section layout, independent of linked images */
_Static_assert(K3_STATIC_LAYOUT_WORDS <= K3_IMAGE_MAX_WORDS, "static layout must fit an image");
#define MAX_STRINGS 2048 /* kernel offset templates contain hundreds of literals */
#define MAX_STR 1024 /* native character units, including the terminator */
#define MAX_SWITCH_CASES 128

typedef enum {
    TOK_EOF = 0,
    TOK_INT,
    TOK_VOID, TOK_CONST, TOK_VOLATILE, TOK_EXTERN, TOK_ARROW,
    TOK_CHAR, TOK_SHORT, TOK_UNSIGNED, TOK_SIGNED, TOK_LONG, TOK_BOOL, TOK_TYPEOF,
    TOK_STATIC, TOK_ASM,
    TOK_IDENT,
    TOK_NUM,
    TOK_STR,        /* "..." string literal (raw escapes kept) */
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_DO,
    TOK_SWITCH,
    TOK_CASE,
    TOK_DEFAULT,
    TOK_FOR,
    TOK_RETURN,
    TOK_GOTO,
    TOK_BREAK,
    TOK_CONTINUE,
    TOK_ASSIGN,     /* = */
    TOK_PLUSEQ,     /* += */
    TOK_MINUSEQ,    /* -= */
    TOK_STAREQ,     /* *= */
    TOK_SLASHEQ,    /* /= */
    TOK_PERCENTEQ,  /* %= */
    TOK_PLUS,       /* + */
    TOK_MINUS,      /* - */
    TOK_STAR,       /* * */
    TOK_SLASH,      /* / */
    TOK_PERCENT,    /* % */
    TOK_EQ,         /* == */
    TOK_NEQ,        /* != */
    TOK_LT,         /* < */
    TOK_GT,         /* > */
    TOK_LE,         /* <= */
    TOK_GE,         /* >= */
    TOK_ANDAND,     /* && */
    TOK_OROR,       /* || */
    TOK_BITOR, TOK_ANDEQ, TOK_OREQ, /* native ternary lattice operators */
    TOK_NOT,        /* ! */
    TOK_SIZEOF,     /* sizeof */
    TOK_ALIGNOF,    /* native word alignment */
    TOK_TYPEDEF,    /* native scalar aliases */
    TOK_ENUM,       /* enum */
    TOK_STRUCT, TOK_UNION, /* aggregate tags */
    TOK_DOT,        /* . */
    TOK_ELLIPSIS,   /* ... */
    TOK_AMP,        /* & */
    TOK_SHL,        /* << */
    TOK_SHR,        /* >> */
    TOK_LPAREN,     /* ( */
    TOK_RPAREN,     /* ) */
    TOK_LBRACE,     /* { */
    TOK_RBRACE,     /* } */
    TOK_COMMA,      /* , */
    TOK_LBRACKET,   /* [ */
    TOK_RBRACKET,   /* ] */
    TOK_SEMI,       /* ; */
    TOK_QUESTION,   /* ? */
    TOK_COLON,      /* : */
    TOK_INC,        /* ++ */
    TOK_DEC         /* -- */
} token_type;

typedef struct {
    token_type type;
    char text[MAX_IDENT];
    int64_t val;
    int line;
    bool unsigned_literal,long_literal;
} token;

static token g_tokens[MAX_TOKENS];
static size_t g_token_count = 0;
static size_t g_token_pos = 0;

static int g_label_counter = 0;
static int64_t g_stack_value = 6560;
static bool g_uses_divmod = false;
static bool g_uses_lattice = false;
static bool g_uses_index_addr;
static bool g_project_u9,g_project_u18;
enum { UWORD_MUL=1, UWORD_DIV=2, UWORD_SHL=4, UWORD_SHR=8 };
static unsigned g_unsigned_ops;
static bool g_parsing_unsigned_runtime;
static bool g_no_startup;
static bool g_gnu_void_arithmetic,g_wrap_signed,g_wrap_pointers,g_verbose_asm;
static bool g_link_symbols,g_sections;
static bool g_group_functions,g_group_data;
static const char *g_u32_runtime_path;
static FILE *g_u32_runtime_file;
static bool g_uses_u32;
static FILE *g_codegen_file;
static char *g_source;
static FILE *g_cold_code,*g_ref_code,*g_init_code,*g_sched_code,*g_noinstr_code,*g_softirq_code,*g_cpuidle_code;
static bool g_forcing_inline;
static bool g_current_noreturn,g_expression_noreturn;
#define MAX_STAGES 130
#define MAX_FRAGMENTS 1024
static FILE *g_stages[MAX_STAGES];
static char *g_fragments[MAX_FRAGMENTS];
static int g_fragment_count;
static size_t g_fragment_bytes;

#include "k3cc_diag.inc"
#include "k3cc_initcalls.inc"

enum data_placement { DATA_DEFAULT, DATA_WRITABLE, DATA_REFERENCE };
typedef struct { bool weak,no_instrument,pure,const_function,cold,maybe_unused,no_return,warn_unused,scan_format,alloc_result,force_inline,no_inline,sched_text,noinstr_text,cpuidle_text,softirq_text,ref_text,init_text,init_data,once_data,retain,initial_thread,setup,init_rodata,param,modinfo,linux_notes; enum data_placement explicit_data; int sched_class,initcall,format,first,alloc_count,alloc_size; unsigned nonnull; } function_contract;
typedef struct {
    function_contract contract;
    char name[MAX_IDENT];
    int arity;
    bool defined;
    bool internal, variadic;
    bool deferred, reachable, has_asm, address_taken;
    int template_id;
    long begin,end;
    int result_type, parameter_types[MAX_ARGS];
} function_symbol;
typedef struct {
    char name[MAX_IDENT];
    int arity, line, caller, callee;
    int argument_types[MAX_ARGS];
    bool result_was_unknown,unevaluated;
} function_call;
static function_symbol *g_functions;
static size_t g_function_capacity;
static size_t g_function_count;
static int g_inline_caller=-1;
static FILE *g_inline_code;
static bool g_asm_function_refs;
/* Address uses in deferred bodies follow the same reachability graph as
 * calls. Static data relocations remain unconditional roots. */
typedef struct { int owner, target; } address_use;
static address_use g_address_uses[MAX_TOKENS];
static size_t g_address_count;
static void record_address_use(int target)
{
    g_functions[target].address_taken=true;
    if(g_inline_caller<0 || !g_sections || !g_link_symbols)
        g_functions[target].reachable=true;
    else {
        if(g_address_count==MAX_TOKENS) {
            fprintf(stderr,"k3cc: function address use capacity exceeded\n");
            exit(1);
        }
        g_address_uses[g_address_count++]=(address_use){g_inline_caller,target};
    }
}
static function_call g_calls[MAX_TOKENS];
static size_t g_call_count;

static void release_record_fields(void);
static void close_compiler_files(void)
{
    release_record_fields();
    free(g_functions);
    free(g_source);
    if (g_u32_runtime_file) fclose(g_u32_runtime_file);
    g_u32_runtime_file = NULL;
    if (g_codegen_file) fclose(g_codegen_file);
    g_codegen_file = NULL;
    for(int i=0;i<MAX_STAGES;i++) if(g_stages[i]) fclose(g_stages[i]);
    for(int i=0;i<g_fragment_count;i++) free(g_fragments[i]);
}

static int find_function(const char *name)
{
    for (size_t i=0;i<g_function_count;i++)
        if (strcmp(g_functions[i].name,name)==0) return (int)i;
    return -1;
}

static bool type_assignable(int destination, int source);
static bool direct_argument_matches(int destination,int source);
static bool type_signature_equal(int first, int second);
static void record_function(const char *name, int arity, bool defined, bool internal,
                            int result_type, const int *parameters, bool variadic, int line)
{
    if(defined && strcmp(name,"main")==0 && (arity!=0 || variadic || result_type!=1))
        native_diagnostic("main",line,"native main entry requires int result and zero parameters");
    int found=find_function(name);
    if (found>=0) {
        function_symbol *f=&g_functions[found];
        bool conflict=f->arity!=arity || f->variadic!=variadic || !type_signature_equal(f->result_type,result_type);
        for (int i=0;i<arity && !conflict;i++)
            conflict=!type_signature_equal(f->parameter_types[i],parameters[i]);
        if (conflict || (defined && f->defined) || (internal && !f->internal)) {
            fprintf(stderr,"k3cc:%d: error: conflicting declaration or duplicate definition of '%s'\n",line,name);
            exit(1);
        }
        if (defined) f->defined=true;
        return;
    }
    /* Sectioned translation units keep prototypes across token windows.
     * Calls and reachability store indices. No pointer into this table may
     * survive the start of another top-level declaration. */
    if (g_function_count==g_function_capacity) {
        size_t limit=g_sections ? MAX_TOKENS : MAX_FUNCTIONS;
        if(g_function_count==limit) {
            fprintf(stderr,"k3cc:%d: error: too many functions\n",line);
            exit(1);
        }
        size_t capacity=g_function_capacity ? 2*g_function_capacity : 64;
        if(capacity>limit) capacity=limit;
        function_symbol *grown=realloc(g_functions,capacity*sizeof(*grown));
        if(!grown) {
            fprintf(stderr,"k3cc:%d: error: cannot allocate function table\n",line);
            exit(1);
        }
        g_functions=grown;
        g_function_capacity=capacity;
    }
    function_symbol *f=&g_functions[g_function_count++];
    *f=(function_symbol){0};
    snprintf(f->name,sizeof(f->name),"%s",name);
    f->variadic=variadic;f->arity=arity;f->defined=defined;f->internal=internal;f->result_type=result_type;
    for (int i=0;i<arity;i++) f->parameter_types[i]=parameters[i];
}

static void record_call(const char *name, int arity, const int *arguments, bool unknown, int line)
{
    if (g_call_count==MAX_TOKENS) { fprintf(stderr,"k3cc:%d: error: too many function calls\n",line); exit(1); }
    if(unknown) native_diagnostic("implicit-function-declaration",line,"native function call precedes its declaration");
    function_call *call=&g_calls[g_call_count++];
    snprintf(call->name,sizeof(call->name),"%s",name);
    call->caller=g_inline_caller;
    call->arity=arity;call->line=line;call->result_was_unknown=unknown;
    for (int i=0;i<arity;i++) call->argument_types[i]=arguments[i];
}

static void validate_calls(void)
{
    for (size_t i=0;i<g_call_count;i++) {
        function_call *call=&g_calls[i];
        int function=find_function(call->name);
        if (function<0) {
            fprintf(stderr,"k3cc:%d: error: undeclared function '%s'\n",call->line,call->name);
            exit(1);
        }
        if (g_functions[function].internal && !g_functions[function].defined) {
            fprintf(stderr,"k3cc:%d: error: static function '%s' has no definition\n",call->line,call->name);
            exit(1);
        }
        if (call->arity<g_functions[function].arity ||
            (!g_functions[function].variadic && g_functions[function].arity!=call->arity)) {
            fprintf(stderr,"k3cc:%d: error: '%s' expects %d argument%s, got %d\n",call->line,
                    call->name,g_functions[function].arity,g_functions[function].arity==1?"":"s",call->arity);
            exit(1);
        }
        function_symbol *f=&g_functions[function];
        if (call->result_was_unknown && f->result_type!=1) {
            fprintf(stderr,"k3cc:%d: error: non-word return type requires an earlier declaration of '%s'\n",call->line,call->name);
            exit(1);
        }
        for (int a=0;a<f->arity;a++) {
            if (!direct_argument_matches(f->parameter_types[a],call->argument_types[a])) {
                fprintf(stderr,"k3cc:%d: error: incompatible argument %d to '%s'\n",call->line,a+1,call->name);
                exit(1);
            }
        }

    }
    if (!g_no_startup) {
        int main_function=find_function("main");
        if (main_function<0 || g_functions[main_function].arity!=0) {
            fprintf(stderr,"k3cc: error: startup requires a declared zero-argument main\n");
            exit(1);
        }
    }
}

static int u32_builtin(const char *name, const char **label)
{
    static const struct { const char *suffix; int arity; } operations[] = {
        {"and", 2}, {"or", 2}, {"xor", 2}, {"not", 1}, {"add", 2},
        {"sub", 2}, {"mul", 2}, {"shl", 2}, {"shr", 2}, {"clz", 1},
        {"div", 2}, {"mod", 2}
    };
    static char target[64];
    const char prefix[] = "__builtin_k3_u32_";
    if (strncmp(name, prefix, sizeof(prefix) - 1) != 0) return -1;
    const char *suffix = name + sizeof(prefix) - 1;
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); ++i) {
        if (strcmp(suffix, operations[i].suffix) == 0) {
            snprintf(target, sizeof(target), "__k3_u32_%s", operations[i].suffix);
            *label = target;
            return operations[i].arity;
        }
    }
    return -1;
}

/* Stack of enclosing loops for break/continue. */
#define MAX_LOOP_DEPTH 32
static int g_break_labels[MAX_LOOP_DEPTH];
static bool g_has_break[MAX_LOOP_DEPTH],g_has_continue[MAX_LOOP_DEPTH];
static int g_continue_labels[MAX_LOOP_DEPTH];
static int g_loop_depth = 0;

/* Variable Symbol Table */
typedef struct {
    char name[MAX_IDENT];
    bool is_global;
    int index;      /* 0 for 1st local, 1 for 2nd local, etc. */
    int size;       /* Storage words; array identity is independent of size. */
    bool is_array;
    int struct_idx; /* -1 for non-struct, >=0 index into g_structs */
    int type;
    int line;
    int cleanup; /* function index + 1, zero when inactive */
    size_t cleanup_token;
    bool used,diagnosed,parameter;
} var_symbol;

static var_symbol g_locals[MAX_VARS];
static size_t g_local_count = 0; /* number of symbols */
static size_t g_frame_words = 0; /* scoped slot extent, not runtime SP */
static size_t g_frame_max,g_scope_local_start;
static int g_frame_label,g_statement_parse_depth,g_statement_marker=-1;
static int g_loop_markers[MAX_LOOP_DEPTH];
static bool g_in_function,g_last_statement_falls=true;
static int g_block_depth;

static char g_globals[MAX_GLOBALS][MAX_IDENT];
static int64_t g_global_values[MAX_GLOBALS];
static int g_global_sizes[MAX_GLOBALS];
static int g_global_types[MAX_GLOBALS];
static int g_initcall[MAX_GLOBALS],g_sched_class[MAX_GLOBALS];
static bool g_global_initialized[MAX_GLOBALS];
static enum data_placement g_explicit_data[MAX_GLOBALS];
static bool g_global_external[MAX_GLOBALS],g_init_data[MAX_GLOBALS],g_once_data[MAX_GLOBALS],g_initial_thread[MAX_GLOBALS],g_param[MAX_GLOBALS],g_modinfo[MAX_GLOBALS],g_linux_notes[MAX_GLOBALS],g_setup[MAX_GLOBALS],g_init_rodata[MAX_GLOBALS];
static bool g_global_is_array[MAX_GLOBALS];
static bool g_global_weak[MAX_GLOBALS];
static bool g_global_internal[MAX_GLOBALS],g_global_used[MAX_GLOBALS];
static int g_global_line[MAX_GLOBALS];
static size_t g_global_count = 0;
static size_t g_global_uses[MAX_GLOBALS],g_global_invocations[MAX_GLOBALS];
static bool g_global_record_callback[MAX_GLOBALS];

/* Constant array initializers for globals are collected while parsing and
 * emitted in the data section at the end.  A single pool bounded by the VM
 * memory size keeps the compiler allocation-free. */
static int64_t g_init_pool[K3_MAX_WORDS];
static size_t g_init_pool_used = 0;
static bool g_sparse_init[MAX_GLOBALS];
static int g_sparse_offset[K3_MAX_WORDS];
static size_t g_sparse_order[K3_MAX_WORDS];
static size_t g_global_init_start[MAX_GLOBALS];
static int g_global_init_counts[MAX_GLOBALS];
static int g_global_struct_idx[MAX_GLOBALS]; /* -1 unless a struct instance */
static char g_global_references[MAX_GLOBALS][MAX_IDENT+16];
static char g_init_references[K3_MAX_WORDS][MAX_IDENT+16];

/* ── Struct type table ─────────────────────────────────────────────────────
 * Supports: struct Foo { int a; int b[4]; };
 * Member access:  var.field  (load)  or  var.field = expr  (store)
 * Each struct occupies (sum of member sizes) words in the frame/global data.
 */
#define MAX_STRUCTS  256 /* real kernel device-table declarations */
#define MAX_FIELDS   128 /* flat output per-record contract */
#define FIELD_BUDGET (MAX_STRUCTS * MAX_FIELDS)

typedef struct {
    char name[MAX_IDENT];       /* field name */
    int  offset;                /* word offset from struct base */
    int  size;                  /* 1 for scalar, N for array */
    int  type;
    int initializer_span;       /* flattened fields consumed, 0 for a union alternative */
    bool promoted;              /* validated in an anonymous nested record */
} field_def;

typedef struct {
    char      name[MAX_IDENT];
    field_def *fields;
    int       field_capacity;
    int       field_count;
    int       first_arm_fields; /* flattened extent of first anonymous struct in a union */
    int       total_size;       /* sum of all field sizes */
    bool      complete, is_union;
} struct_def;

static struct_def *g_structs;
static int        g_struct_count = 0;

static int g_field_capacity;
static void release_record_fields(void)
{
    for(int i=0;i<g_struct_count;i++) free(g_structs[i].fields);
    free(g_structs);
}

/* Look up a struct by name; returns index or -1. */
static int find_struct(const char *name)
{
    for (int i = 0; i < g_struct_count; ++i)
        if (strcmp(g_structs[i].name, name) == 0) return i;
    return -1;
}

/* Look up a field within a struct; returns its index or -1. */
static int find_field(int si, const char *name)
{
    for (int i = 0; i < g_structs[si].field_count; ++i)
        if (strcmp(g_structs[si].fields[i].name, name) == 0) return i;
    return -1;
}

/* String literals keep their raw source text (escapes included); k3asm
 * decodes them for `.string` directives. */
static int64_t g_string_values[MAX_STRINGS][MAX_STR];
static int g_string_lengths[MAX_STRINGS];
static bool g_string_wide[MAX_STRINGS];
static int g_string_count = 0;
static int g_function_literal=-1;
static const char *g_function_name;
static bool g_section_literal[MAX_STRINGS],g_addressed_literal[MAX_STRINGS];

static size_t g_loop_locals[MAX_LOOP_DEPTH];
static void loop_push(int break_label, int continue_label)
{
    if (g_loop_depth >= MAX_LOOP_DEPTH) {
        fprintf(stderr, "k3cc: error: loops nested too deeply\n");
        exit(1);
    }
    g_loop_locals[g_loop_depth]=g_local_count;
    g_break_labels[g_loop_depth] = break_label;
    g_has_break[g_loop_depth]=g_has_continue[g_loop_depth]=false;
    g_continue_labels[g_loop_depth] = continue_label;
    g_loop_markers[g_loop_depth] = g_statement_marker;
    g_loop_depth++;
}

static void loop_pop(void)
{
    if (g_loop_depth > 0) {
        g_loop_depth--;
    }
}

/* A signed four-trit immediate takes a single instruction. Keep symbolic
 * references in two-cell LI form for the assembler and linker. */
static void emit_integer_load(FILE *out, int reg, int64_t value)
{
    const char *op = value >= -40 && value <= 40 ? "ldi" : "li";
    fprintf(out, "    %s r%d, #%lld\n", op, reg, (long long)value);
}

static void gen_local_addr(FILE *out, int loc)
{
    /* r3 is the frame pointer: it points one word above the first pushed
     * word of this function's frame.  The k-th pushed word of the frame
     * (parameters first, then locals in declaration order) lives at
     * r3 - (k + 1).  Using a frame pointer keeps addresses stable while
     * expression temporaries are pushed on the stack. */
    int extent = g_locals[loc].is_array || g_locals[loc].struct_idx >= 0 ? g_locals[loc].size : 1;
    int offset = -(g_locals[loc].index + extent);
    emit_integer_load(out, 1, offset);
    fprintf(out, "    add r1, r3, r1\n");
}

/* Preserve full T27 address wrap at the signed representation cut.
 * CALL uses r5 as scratch. Ordinary expression evaluation keeps no live
 * value there, but va_copy uses it to transfer a cursor cell. */
static void gen_index_scratch(FILE *out)
{
    g_uses_index_addr = true;
    /* This private leaf returns through r5. A zero delta already leaves
     * the requested address in r1. Keep the C link in r6 throughout. */
    int done=++g_label_counter;
    fprintf(out, "    li r5, .L%d\n    brnz r0, __k3_index_addr\n.L%d:\n",done,done);
}

static void gen_index_addr(FILE *out)
{
    fprintf(out, "    push r5\n");
    gen_index_scratch(out);
    fprintf(out, "    pop r5\n");
}

/* Decode one backslash escape from a character or string literal. */
static int64_t decode_code_unit(const char **cursor,int line,bool wide)
{
    const char *p=*cursor;
    int64_t value=(unsigned char)*p++;
    const int64_t limit=wide ? INT64_C(3812798742493) : 19682;
    if(value=='\\') {
        char escape=*p++;
        switch(escape) {
        case 'a':value=7;break;case 'b':value=8;break;
        case 'f':value=12;break;case 'v':value=11;break;
        case 'n':value=10;break;case 't':value=9;break;case 'r':value=13;break;
        case 'e':value=27;break;
        case '\\':value='\\';break;case '\'':value='\'';break;
        case '"':value='"';break;case '?':value='?';break;
        case 'x':case 'u':case 'U': {
            bool universal=escape!='x';int required=escape=='u' ? 4 : 8;
            if(universal && !wide) { fprintf(stderr,"k3cc:%d: error: universal escape requires a native wide literal\n",line);exit(1); }
            value=0;int digits=0;
            while(isxdigit((unsigned char)*p) && (!universal || digits<required)) {
                int digit=isdigit((unsigned char)*p) ? *p-'0' : tolower((unsigned char)*p)-'a'+10;
                if(value>(limit-digit)/16) {
                    fprintf(stderr,"k3cc:%d: error: escape outside native %s character range\n",line,wide ? "27-trit wide" : "nine-trit");exit(1);
                }
                value=value*16+digit;p++;digits++;
            }
            if(!digits || (universal && digits!=required)) { fprintf(stderr,"k3cc:%d: error: incomplete character escape\n",line);exit(1); }
            if(universal && (value>0x10ffff || (value>=0xd800 && value<=0xdfff))) {
                fprintf(stderr,"k3cc:%d: error: universal escape is not a Unicode scalar\n",line);exit(1);
            }
            break;
        }
        default:
            if(escape>='0' && escape<='7') {
                value=escape-'0';
                for(int i=1;i<3 && *p>='0' && *p<='7';i++) value=value*8+*p++-'0';
            } else { fprintf(stderr,"k3cc:%d: error: unsupported character escape\n",line);exit(1); }
        }
    } else if(wide && value>=128) {
        int continuation;int64_t minimum;
        if(value>=0xc2 && value<=0xdf) { continuation=1;minimum=0x80;value-=0xc0; }
        else if(value>=0xe0 && value<=0xef) { continuation=2;minimum=0x800;value-=0xe0; }
        else if(value>=0xf0 && value<=0xf4) { continuation=3;minimum=0x10000;value-=0xf0; }
        else { fprintf(stderr,"k3cc:%d: error: invalid UTF-8 wide source character\n",line);exit(1); }
        for(int i=0;i<continuation;i++) {
            unsigned char next=(unsigned char)*p;
            if(next<0x80 || next>0xbf) { fprintf(stderr,"k3cc:%d: error: incomplete UTF-8 wide source character\n",line);exit(1); }
            p++;value=value*64+next-0x80;
        }
        if(value<minimum || value>0x10ffff || (value>=0xd800 && value<=0xdfff)) {
            fprintf(stderr,"k3cc:%d: error: invalid Unicode scalar in wide source\n",line);exit(1);
        }
    }
    *cursor=p;
    return !wide && value>9841 ? value-19683 : value;
}

#define MAX_MACROS 256
typedef struct {
    char name[MAX_IDENT];
    int64_t val;
} macro_def;

static macro_def g_macros[MAX_MACROS];
static int g_macro_count = 0;

static int find_macro(const char *name)
{
    for (int i = 0; i < g_macro_count; ++i) {
        if (strcmp(g_macros[i].name, name) == 0) return i;
    }
    return -1;
}

/* Reuse the lexer window only after a complete, nonempty external
 * declaration. A top-level semicolon is a conservative synchronization
 * point: never split a function body, record, initializer or statement
 * expression. Empty declarations alone cannot force repeated compaction.
 * Symbol tables own their names and code is still staged until validation. */
static void parse_external_declaration(FILE *out);
static void drain_declarations(int line)
{
    int braces=0, brackets=0, parens=0;
    size_t end=0;
    for (size_t i=0;i<g_token_count;i++) {
        switch (g_tokens[i].type) {
        case TOK_LBRACE: braces++; break;
        case TOK_RBRACE: braces--; break;
        case TOK_LPAREN: parens++; break;
        case TOK_RPAREN: parens--; break;
        case TOK_LBRACKET: brackets++; break;
        case TOK_RBRACKET: brackets--; break;
        case TOK_SEMI:
            if (!braces && !parens && !brackets && i && g_tokens[i-1].type!=TOK_SEMI)
                end=i+1;
            break;
        default: break;
        }
    }
    if (!end) {
        fprintf(stderr,"k3cc:%d: error: token capacity exceeded; source was not compiled\n",line);
        exit(1);
    }
    g_tokens[g_token_count].type=TOK_EOF;
    g_tokens[g_token_count].line=line;
    while (g_token_pos<end) parse_external_declaration(g_codegen_file);
    g_token_count-=g_token_pos;
    memmove(g_tokens,g_tokens+g_token_pos,g_token_count*sizeof(*g_tokens));
    g_token_pos=0;
}

/* Lexer */
static void lex_internal(const char *src, const char *basedir, int depth)
{
    const char *p = src;
    int line = 1;

    while (*p) {
        if (isspace((unsigned char)*p)) {
            if (*p == '\n') line++;
            p++;
            continue;
        }

        /* Line comments // and block comments */
        if (*p == '/' && *(p + 1) == '/') {
            p += 2;
            while (*p && *p != '\n') p++;
            continue;
        }
        if (*p == '/' && *(p + 1) == '*') {
            p += 2;
            while (*p && !(*p == '*' && *(p + 1) == '/')) {
                if (*p == '\n') line++;
                p++;
            }
            if (!*p) { fprintf(stderr,"k3cc:%d: error: unterminated block comment\n",line);exit(1); }
            p += 2;
            continue;
        }

        /* Preprocessor directives (#include, #define, header guards) */
        if (*p == '#') {
            p++;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "include", 7) == 0 &&
                (p[7] == ' ' || p[7] == '\t' || p[7] == '"' || p[7] == '<')) {
                p += 7;
                while (*p == ' ' || *p == '\t') p++;
                char delim = *p;
                if (delim == '"' || delim == '<') {
                    char end_delim = (delim == '"') ? '"' : '>';
                    p++;
                    char inc_name[512];
                    size_t k = 0;
                    while (*p && *p != end_delim && *p != '\n' &&
                           k < sizeof(inc_name) - 1) {
                        inc_name[k++] = *p++;
                    }
                    inc_name[k] = '\0';
                    if (*p == end_delim) p++;

                    char full_path[1024];
                    if (basedir != NULL && basedir[0] != '\0' && inc_name[0] != '/') {
                        snprintf(full_path, sizeof(full_path), "%s/%s", basedir, inc_name);
                    } else {
                        snprintf(full_path, sizeof(full_path), "%s", inc_name);
                    }

                    FILE *finc = fopen(full_path, "rb");
                    if (!finc) {
                        finc = fopen(inc_name, "rb");
                    }
                    if (finc) {
                        fseek(finc, 0, SEEK_END);
                        long isz = ftell(finc);
                        fseek(finc, 0, SEEK_SET);
                        char *isrc = (char *)malloc((size_t)isz + 1);
                        if (isrc) {
                            if (fread(isrc, 1, (size_t)isz, finc) == (size_t)isz) {
                                isrc[isz] = '\0';
                                char new_basedir[1024];
                                memcpy(new_basedir, full_path, strlen(full_path) + 1);
                                char *s = strrchr(new_basedir, '/');
                                if (s) *s = '\0'; else new_basedir[0] = '\0';

                                if (depth < 8) {
                                    lex_internal(isrc, new_basedir, depth + 1);
                                }
                            }
                            free(isrc);
                        }
                        fclose(finc);
                    }
                }
            } else if (strncmp(p, "define", 6) == 0 &&
                       (p[6] == ' ' || p[6] == '\t')) {
                p += 6;
                while (*p == ' ' || *p == '\t') p++;
                if (isalpha((unsigned char)*p) || *p == '_') {
                    char mname[MAX_IDENT];
                    size_t k = 0;
                    while ((isalnum((unsigned char)*p) || *p == '_') &&
                           k < sizeof(mname) - 1) {
                        mname[k++] = *p++;
                    }
                    mname[k] = '\0';
                    while (*p == ' ' || *p == '\t') p++;
                    if (isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '\'') {
                        int64_t mval = 0;
                        if (*p == '\'') {
                            p++;
                            if (!*p || *p=='\n' || *p=='\'') {
                                fprintf(stderr,"k3cc:%d: error: invalid character macro\n",line);exit(1);
                            }
                            mval = decode_code_unit(&p,line,false);
                            if (*p != '\'') {
                                fprintf(stderr,"k3cc:%d: error: invalid character macro\n",line);exit(1);
                            }
                            p++;
                        } else {
                            char *end = NULL;
                            errno = 0;
                            mval = strtoll(p, &end, 0);
                            if (errno == ERANGE || mval < INT64_C(-3812798742493) ||
                                mval > INT64_C(3812798742493)) {
                                fprintf(stderr, "k3cc: error: macro outside 27-trit range\n");
                                exit(1);
                            }
                            p = end;
                        }
                        while (*p==' ' || *p=='\t' || *p=='\r') p++;
                        if (*p && *p!='\n' && !(p[0]=='/' && (p[1]=='/' || p[1]=='*'))) {
                            fprintf(stderr,"k3cc:%d: error: complex or suffixed macro requires preprocessing; no implicit native type alias\n",line);exit(1);
                        }
                        int existing = find_macro(mname);
                        if (existing<0 && g_macro_count==MAX_MACROS) {
                            fprintf(stderr,"k3cc:%d: error: macro capacity exceeded\n",line);exit(1);
                        }
                        int idx = (existing >= 0) ? existing : g_macro_count++;
                        snprintf(g_macros[idx].name, sizeof(g_macros[idx].name), "%s", mname);
                        g_macros[idx].val = mval;
                    }
                }
            }
            while (*p && *p != '\n') p++;
            continue;
        }

        if (g_token_count == MAX_TOKENS - 1) drain_declarations(line);
        token *tok = &g_tokens[g_token_count++];
        tok->line = line;
        tok->text[0] = '\0';
        tok->val = 0;tok->unsigned_literal=false;tok->long_literal=false;

        bool wide=*p=='L' && (p[1]=='"' || p[1]=='\'');
        if(wide) p++;
        if (*p == '"') {
            if (g_string_count >= MAX_STRINGS) {
                fprintf(stderr, "k3cc: error: too many string literals "
                                "(maximum %d)\n", MAX_STRINGS);
                exit(1);
            }
            int idx = g_string_count;g_string_wide[idx]=wide;
            int n = 0;
            p++;
            while (*p && *p != '"') {
                if(*p=='\\' && p[1]=='\n') { p+=2;line++;continue; }
                if(*p=='\n') {
                    fprintf(stderr,"k3cc:%d: error: newline in string literal\n",line);exit(1);
                }
                if(n==MAX_STR-1) {
                    fprintf(stderr,"k3cc:%d: error: string literal too long (maximum %d characters)\n",line,MAX_STR-1);exit(1);
                }
                g_string_values[idx][n++]=decode_code_unit(&p,line,wide);
            }
            if(*p!='"') { fprintf(stderr,"k3cc:%d: error: unterminated string literal\n",line);exit(1); }
            p++;g_string_lengths[idx]=n;
            tok->type = TOK_STR;
            tok->val = idx;
            g_string_count++;
            continue;
        }

        if (*p == '\'') {
            p++;
            if(*p=='\'' || *p=='\0' || *p=='\n') {
                fprintf(stderr,"k3cc:%d: error: empty or unterminated character literal\n",line);exit(1);
            }
            int64_t c=decode_code_unit(&p,line,wide);
            if (*p != '\'') {
                fprintf(stderr,
                        "k3cc:%d: error: unterminated character literal\n",
                        line);
                exit(1);
            }
            p++;
            tok->type = TOK_NUM;
            tok->val = c;
            continue;
        }

        if (isdigit((unsigned char)*p)) {
            char *end;errno=0;
            uint64_t natural=strtoull(p,&end,0);
            bool hexadecimal=p[0]=='0' && (p[1]=='x' || p[1]=='X');
            const char *suffix=end;
            if(*suffix=='u' || *suffix=='U') { tok->unsigned_literal=true;suffix++; }
            if(*suffix=='l' || *suffix=='L') { tok->long_literal=true;suffix++; }
            if(!tok->unsigned_literal && (*suffix=='u' || *suffix=='U')) { tok->unsigned_literal=true;suffix++; }
            if(isalnum((unsigned char)*suffix) || *suffix=='_') {
                fprintf(stderr,"k3cc:%d: error: unsupported or invalid integer literal suffix\n",line);exit(1);
            }
            if(hexadecimal && natural>UINT64_C(3812798742493)) tok->unsigned_literal=true;
            if(errno==ERANGE || natural>=UINT64_C(7625597484987) ||
               (!tok->unsigned_literal && natural>UINT64_C(3812798742493))) {
                fprintf(stderr,"k3cc:%d: error: integer outside native 27-trit range\n",line);exit(1);
            }
            tok->type=TOK_NUM;
            tok->val=natural<=UINT64_C(3812798742493) ? (int64_t)natural :
                     (int64_t)natural-INT64_C(7625597484987);
            p=suffix;continue;
        }

        if (isalpha((unsigned char)*p) || *p == '_') {
            size_t i = 0;
            size_t limit = g_sections ? MAX_IDENT : K3_PLAIN_IDENT;
            while ((isalnum((unsigned char)*p) || *p == '_') && i < limit - 1) {
                tok->text[i++] = *p++;
            }
            tok->text[i] = '\0';
            if (isalnum((unsigned char)*p) || *p=='_') {
                fprintf(stderr,"k3cc:%d: error: identifier exceeds compiler capacity\n",line);
                exit(1);
            }

            int mi = find_macro(tok->text);
            if (mi >= 0) {
                tok->type = TOK_NUM;
                tok->val = g_macros[mi].val;
                continue;
            }

            if (strcmp(tok->text, "int") == 0) tok->type = TOK_INT;
            else if (strcmp(tok->text, "static") == 0) tok->type = TOK_STATIC;
            else if (strcmp(tok->text, "char") == 0) tok->type = TOK_CHAR;
            else if (strcmp(tok->text, "short") == 0) tok->type = TOK_SHORT;
            else if (strcmp(tok->text, "unsigned") == 0) tok->type = TOK_UNSIGNED;
            else if (strcmp(tok->text, "signed") == 0) tok->type = TOK_SIGNED;
            else if (strcmp(tok->text, "long") == 0) tok->type = TOK_LONG;
            else if (strcmp(tok->text, "_Bool") == 0) tok->type = TOK_BOOL;
            else if (strcmp(tok->text, "void") == 0) tok->type = TOK_VOID;
            else if (strcmp(tok->text, "const") == 0) tok->type = TOK_CONST;
            else if (strcmp(tok->text, "asm") == 0 || strcmp(tok->text, "__asm__") == 0 || strcmp(tok->text, "__asm") == 0) tok->type = TOK_ASM;
            else if (strcmp(tok->text, "volatile") == 0 || strcmp(tok->text, "__volatile__") == 0) tok->type = TOK_VOLATILE;
            else if (strcmp(tok->text, "extern") == 0) tok->type = TOK_EXTERN;
            else if (strcmp(tok->text, "enum") == 0) tok->type = TOK_ENUM;
            else if (strcmp(tok->text, "typeof") == 0 || strcmp(tok->text, "__typeof__") == 0 || strcmp(tok->text, "__typeof") == 0) tok->type = TOK_TYPEOF;
            else if (strcmp(tok->text, "if") == 0) tok->type = TOK_IF;
            else if (strcmp(tok->text, "else") == 0) tok->type = TOK_ELSE;
            else if (strcmp(tok->text, "while") == 0) tok->type = TOK_WHILE;
            else if (strcmp(tok->text, "do") == 0) tok->type = TOK_DO;
            else if (strcmp(tok->text, "switch") == 0) tok->type = TOK_SWITCH;
            else if (strcmp(tok->text, "case") == 0) tok->type = TOK_CASE;
            else if (strcmp(tok->text, "default") == 0) tok->type = TOK_DEFAULT;
            else if (strcmp(tok->text, "for") == 0) tok->type = TOK_FOR;
            else if (strcmp(tok->text, "return") == 0) tok->type = TOK_RETURN;
            else if (strcmp(tok->text, "goto") == 0) tok->type = TOK_GOTO;
            else if (strcmp(tok->text, "break") == 0) tok->type = TOK_BREAK;
            else if (strcmp(tok->text, "continue") == 0) tok->type = TOK_CONTINUE;
            else if (strcmp(tok->text, "sizeof") == 0) tok->type = TOK_SIZEOF;
            else if (strcmp(tok->text, "_Alignof") == 0 || strcmp(tok->text, "__alignof__") == 0) tok->type = TOK_ALIGNOF;
            else if (strcmp(tok->text, "typedef") == 0) tok->type = TOK_TYPEDEF;
            else if (strcmp(tok->text, "struct") == 0) tok->type = TOK_STRUCT;
            else if (strcmp(tok->text, "union") == 0) tok->type = TOK_UNION;
            else tok->type = TOK_IDENT;
            continue;
        }

        if (*p == '-' && *(p + 1) == '>') { tok->type = TOK_ARROW; p += 2; continue; }
        if (*p == '=' && *(p + 1) == '=') { tok->type = TOK_EQ; p += 2; continue; }
        if (*p == '!' && *(p + 1) == '=') { tok->type = TOK_NEQ; p += 2; continue; }
        if (*p == '<' && *(p + 1) == '<') { tok->type = TOK_SHL; p += 2; continue; }
        if (*p == '>' && *(p + 1) == '>') { tok->type = TOK_SHR; p += 2; continue; }
        if (*p == '&' && *(p + 1) == '&') { tok->type = TOK_ANDAND; p += 2; continue; }
        if (*p == '|' && *(p + 1) == '|') { tok->type = TOK_OROR; p += 2; continue; }
        if (*p == '&' && *(p + 1) == '=') { tok->type = TOK_ANDEQ; p += 2; continue; }
        if (*p == '|' && *(p + 1) == '=') { tok->type = TOK_OREQ; p += 2; continue; }
        if (*p == '+' && *(p + 1) == '=') { tok->type = TOK_PLUSEQ; p += 2; continue; }
        if (*p == '-' && *(p + 1) == '=') { tok->type = TOK_MINUSEQ; p += 2; continue; }
        if (*p == '*' && *(p + 1) == '=') { tok->type = TOK_STAREQ; p += 2; continue; }
        if (*p == '/' && *(p + 1) == '=') { tok->type = TOK_SLASHEQ; p += 2; continue; }
        if (*p == '%' && *(p + 1) == '=') { tok->type = TOK_PERCENTEQ; p += 2; continue; }
        if (*p == '+' && *(p + 1) == '+') { tok->type = TOK_INC; p += 2; continue; }
        if (*p == '-' && *(p + 1) == '-') { tok->type = TOK_DEC; p += 2; continue; }
        if (*p == '<' && *(p + 1) == '=') { tok->type = TOK_LE; p += 2; continue; }
        if (*p == '>' && *(p + 1) == '=') { tok->type = TOK_GE; p += 2; continue; }

        switch (*p) {
        case '=': tok->type = TOK_ASSIGN; p++; break;
        case '+': tok->type = TOK_PLUS; p++; break;
        case '-': tok->type = TOK_MINUS; p++; break;
        case '*': tok->type = TOK_STAR; p++; break;
        case '/': tok->type = TOK_SLASH; p++; break;
        case '%': tok->type = TOK_PERCENT; p++; break;
        case '<': tok->type = TOK_LT; p++; break;
        case '>': tok->type = TOK_GT; p++; break;
        case '!': tok->type = TOK_NOT; p++; break;
        case '&': tok->type = TOK_AMP; p++; break;
        case '|': tok->type = TOK_BITOR; p++; break;
        case '(': tok->type = TOK_LPAREN; p++; break;
        case ')': tok->type = TOK_RPAREN; p++; break;
        case '{': tok->type = TOK_LBRACE; p++; break;
        case '}': tok->type = TOK_RBRACE; p++; break;
        case ',': tok->type = TOK_COMMA; p++; break;
        case '[': tok->type = TOK_LBRACKET; p++; break;
        case ']': tok->type = TOK_RBRACKET; p++; break;
        case ';': tok->type = TOK_SEMI; p++; break;
        case '?': tok->type = TOK_QUESTION; p++; break;
        case ':': tok->type = TOK_COLON; p++; break;
        case '.':
            if(p[1]=='.' && p[2]=='.') { tok->type=TOK_ELLIPSIS;p+=3; }
            else { tok->type=TOK_DOT;p++; }
            break;
        default:
            fprintf(stderr, "k3cc:%d: error: unexpected character '%c'\n", line, *p);
            exit(1);
        }
    }

}

static void lex(const char *src, const char *basedir)
{
    g_token_count = 0;
    g_token_pos = 0;
    static const macro_def native[] = {
        {"__K3_C_ABI_VERSION__", 1}, {"__K3_WORD_TRITS__", 27},
        {"__K3_TRYTE_TRITS__", 9}, {"__K3_WORD_UNITS__", 1},
        {"__K3_WORD_MAX__", INT64_C(3812798742493)}
    };
    memcpy(g_macros, native, sizeof(native));
    g_macro_count = (int)(sizeof(native) / sizeof(native[0]));
    lex_internal(src, basedir, 0);
    g_tokens[g_token_count].type = TOK_EOF;
    g_tokens[g_token_count].line = 1;
}

static token *cur_tok(void)
{
    return &g_tokens[g_token_pos];
}

static token *advance_tok(void)
{
    if (g_token_pos < g_token_count) {
        g_token_pos++;
    }
    return &g_tokens[g_token_pos];
}

static bool match_tok(token_type t)
{
    if (cur_tok()->type == t) {
        advance_tok();
        return true;
    }
    return false;
}

static void expect_tok(token_type t, const char *msg)
{
    if (!match_tok(t)) {
        fprintf(stderr, "k3cc:%d: error: expected %s\n", cur_tok()->line, msg);
        exit(1);
    }
}

/* Code Generator Forward Declarations */
static void parse_expression(FILE *out);
static void parse_statement(FILE *out,bool block_item);
static void parse_block(FILE *out);
static void emit_cond_jump(FILE *out, const char *cond, int label);

static int find_local(const char *name)
{
    for (size_t i = g_local_count; i > 0; --i) {
        if (strcmp(g_locals[i-1].name, name) == 0) {
            return (int)i-1;
        }
    }
    return -1;
}

static int find_global(const char *name)
{
    for (size_t i = 0; i < g_global_count; ++i) {
        if (strcmp(g_globals[i], name) == 0) return (int)i;
    }
    return -1;
}

/* A local target fits REL17 throughout the image. Use the same r5
 * scratch as JMP label, avoiding an absolute target load and relocation. */
#define K3_LOCAL_JUMP "    ldi r5, #0\n    brz r5, .L%d\n"
#include "k3cc_types.inc"
#define C_WORD_MAX INT64_C(3812798742493)
#define C_WORD_RANGE INT64_C(7625597484987)
#include "k3cc_expr.inc"
#include "k3cc_const.inc"
/* Function label identifiers live in the current lexer window. Token
 * recycling happens only between complete external declarations. */
typedef struct {
    const char *name;
    int id,marker;
    size_t cleanup_token;
    bool defined,local,expired,used;
} jump_target;
static jump_target g_targets[MAX_TOKENS/2];
static int g_target_count,g_label_definitions;

static int add_jump_target(const char *name,bool local)
{
    if(g_target_count==MAX_TOKENS/2) type_error("too many function labels");
    int i=g_target_count++;
    g_targets[i]=(jump_target){.name=name,.id=++g_label_counter,.local=local,.marker=g_statement_marker};
    return i;
}

/* Local labels shadow function labels only within the declaring block.
 * Keep their records for unresolved goto diagnostics at function end. */
static int declare_local_labels(void)
{
    int first=g_target_count;
    while(cur_tok()->type==TOK_IDENT && !strcmp(cur_tok()->text,"__label__")) {
        advance_tok();
        do {
            const char *name=cur_tok()->text;
            expect_tok(TOK_IDENT,"local label name");
            for(int i=first;i<g_target_count;i++)
                if(!strcmp(g_targets[i].name,name)) type_error("duplicate local label declaration");
            add_jump_target(name,true);
        } while(match_tok(TOK_COMMA));
        expect_tok(TOK_SEMI,"';' after local labels");
    }
    return g_target_count-first;
}
static void expire_local_labels(int first,int count)
{
    for(int i=first;i<first+count;i++) g_targets[i].expired=true;
}
static int jump_label(const char *name,bool definition)
{
    int i=g_target_count-1;
    while(i>=0 && (g_targets[i].expired || strcmp(g_targets[i].name,name))) i--;
    /* A jump across staged fragments would bypass saving or restoring r7. */
    if(i<0) {
        if(g_statement_parse_depth) type_error("statement expression requires a local label");
        i=add_jump_target(name,false);
    }
    if(g_targets[i].marker!=g_statement_marker) type_error("jump crosses statement expression boundary");
    /* The innermost live declaration identifies its entire lexical cleanup
     * chain. Sibling blocks can reuse both a stack slot and a destructor.
     * Only a jump within the same chain needs no cleanup or initialization. */
    size_t active=0;
    for(size_t j=g_local_count;j>0;j--)
        if(g_locals[j-1].cleanup) { active=g_locals[j-1].cleanup_token;break; }
    if((g_targets[i].used || g_targets[i].defined) && g_targets[i].cleanup_token!=active)
        type_error("goto crosses cleanup boundary");
    g_targets[i].cleanup_token=active;
    if(!definition) g_targets[i].used=true;
    if(definition) {
        if(g_targets[i].defined) type_error("duplicate statement label");
        g_targets[i].defined=true;
        g_label_definitions++;
    }
    return g_targets[i].id;
}
#include "k3cc_decl.inc"
#include "k3cc_unsigned.inc"
static void parse_statement_labels(FILE *out)
{
    while(cur_tok()->type==TOK_IDENT && g_tokens[g_token_pos+1].type==TOK_COLON) {
        int label=jump_label(cur_tok()->text,true);
        advance_tok();advance_tok();
        fprintf(out,".L%d:\n",label);
    }
}
#include "k3cc_statement.inc"
#include "k3cc_asm.inc"

/* Keep calls available for prototype diagnostics but out of the emitted
 * inline dependency closure, just as for unselected _Generic arms. */
static void mark_unevaluated_calls(size_t first)
{
    for(size_t i=first;i<g_call_count;i++) g_calls[i].unevaluated=true;
}

static bool parse_condition(FILE *out,bool *always_true,int label,bool repeat,int *known)
{
    size_t first=g_call_count;
    reset_expression_arena();
    int node=parse_comma_node();
    g_last_expression_type=value_type(node);
    bool unlikely=!always_true && g_nodes[node].unlikely;
    int64_t folded;
    if(g_sections && type_is_integer(g_last_expression_type) &&
       constant_query(node) && evaluate_constant(node,&folded)) {
        mark_unevaluated_calls(first);
        if(known) *known=folded!=0;
        /* A label can still enter the other arm from outside the if. */
        unlikely=false;
        if((folded!=0)==repeat) fprintf(out,K3_LOCAL_JUMP,label);
    } else emit_test_jump(out,node,repeat || unlikely,label);
    if(!type_is_integer(g_last_expression_type) && !type_is_pointer(g_last_expression_type))
        type_error("condition requires a scalar value");
    if(always_true)
        *always_true=g_nodes[node].kind==EX_NUMBER && g_nodes[node].value!=0;
    return unlikely;
}

/* Restore a loop's expression-entry stack, dropping only temporaries from
 * scopes exited by break/continue. The fixed local frame is reserved once. */
static void emit_control_stack_restore(FILE *out,int marker)
{
    if(marker>=0) {
        struct expression_stack_scope *scope=g_expression_stack;
        while(scope && scope->marker!=marker) scope=scope->outer;
        if(!scope) type_error("missing expression stack marker");
        scope->needed=true;
        emit_integer_load(out,1,-marker-1);
        fprintf(out,"    add r1, r3, r1\n    load r7, [r1]\n");
    }
    else fprintf(out,"    li r1, __frame_%d\n    sub r7, r3, r1\n",g_frame_label);
}

/* Pop the whole frame (parameters + locals) and return. */
static void emit_function_return(FILE *out)
{
    fprintf(out, "    mov r7, r3\n    ret\n");
}

/* Local control flow stays inside a linked image, even when sections
 * move. REL17 spans the entire image in either direction. */
_Static_assert(K3_IMAGE_MAX_WORDS <= 64570081, "local REL17 branch reach");
static void emit_cond_jump(FILE *out, const char *cond, int label)
{
    fprintf(out, "    %s r0, .L%d\n", cond, label);
}

/* Scan a switch body for top-level `case`/`default` labels and assign each a
 * fresh label in source order.  Returns the token index of the closing `}`. */
static size_t scan_switch_body(size_t start, bool natural, int64_t *values,
                               int64_t *ends, int *labels,
                               int *count, int *default_label,
                               bool *has_default)
{
    size_t i = start;
    int depth = 0;
    int parens = 0;

    *count = 0;
    *has_default = false;
    *default_label = 0;

    while (g_tokens[i].type != TOK_EOF) {
        token_type t = g_tokens[i].type;
        if (t == TOK_LBRACE) {
            depth++;
        } else if (t == TOK_RBRACE) {
            if (depth == 0) {
                return i;
            }
            depth--;
        } else if (t == TOK_LPAREN) {
            /* _Generic associations can contain a default inside a switch
             * arm. Only labels outside expressions belong to this switch. */
            parens++;
        } else if (t == TOK_RPAREN) {
            parens--;
        } else if (depth == 0 && parens == 0 && t == TOK_CASE) {
            size_t saved=g_token_pos;g_token_pos=i+1;
            int value_type_id;
            int64_t value=parse_integer_constant_expression("case label",&value_type_id);
            int64_t last=value;
            if(match_tok(TOK_ELLIPSIS))
                last=parse_integer_constant_expression("case upper bound",&value_type_id);
            if(natural) {
                if(value<0) value+=INT64_C(7625597484987);
                if(last<0) last+=INT64_C(7625597484987);
            }
            if(last<value) type_error("descending switch case range");
            expect_tok(TOK_COLON,"':' after case value");
            size_t j=g_token_pos-1;g_token_pos=saved;
            if(*count==MAX_SWITCH_CASES) type_error("too many switch case labels");
            for(int k=0;k<*count;k++)
                if(values[k]<=last && value<=ends[k]) type_error("duplicate case value or overlapping range");
            ends[*count] = last;
            values[*count] = value;
            labels[*count] = ++g_label_counter;
            (*count)++;
            i = j; /* continue after the constant */
        } else if (depth == 0 && parens == 0 && t == TOK_DEFAULT) {
            if (*has_default) {
                fprintf(stderr, "k3cc:%d: error: duplicate default label\n",
                        g_tokens[i].line);
                exit(1);
            }
            *has_default = true;
            *default_label = ++g_label_counter;
        }
        i++;
    }

    fprintf(stderr, "k3cc: error: unterminated switch body\n");
    exit(1);
}

/* Branch on a closed interval of balanced words. No subtraction at
 * extrema and no code expansion proportional to the number of values. */
static void emit_case_range(FILE *out,int64_t low,int64_t high,int label)
{
    fprintf(out,"    li r1, #%lld\n    cmp r2, r0, r1\n",(long long)low);
    if(low==high) {
        fprintf(out,"    brz r2, .L%d\n",label);
        return;
    }
    int miss=++g_label_counter;
    fprintf(out,"    brn r2, .L%d\n    li r1, #%lld\n    cmp r2, r0, r1\n",miss,(long long)high);
    fprintf(out,"    brp r2, .L%d\n" K3_LOCAL_JUMP ".L%d:\n",miss,label,miss);
}

/* switch (expr) { case c: ... default: ... } with C fallthrough.  The
 * controlling value stays in r0 while the dispatch chain compares it against
 * each case constant.  Cases must sit directly in the switch body (not inside
 * a nested block), and `break` uses the loop-frame stack with a -1 continue
 * label so `continue` still finds the enclosing loop. */
static bool parse_switch(FILE *out)
{
    size_t saved_locals=g_local_count,saved_words=g_frame_words,saved_scope=g_scope_local_start;
    int saved_aliases=g_alias_count,saved_enums=g_enum_value_count;
    int64_t values[MAX_SWITCH_CASES],ends[MAX_SWITCH_CASES];
    int labels[MAX_SWITCH_CASES];
    int count = 0;
    int default_label = 0;
    bool has_default = false;

    expect_tok(TOK_LPAREN, "'(' after switch");
    parse_expression(out);
    if (!type_is_integer(g_last_expression_type)) type_error("switch requires a native integer value");
    expect_tok(TOK_RPAREN, "')' after switch expression");
    expect_tok(TOK_LBRACE, "'{' after switch");

    g_scope_local_start=g_local_count;
    size_t body_start = g_token_pos;
    bool natural=type_is_unsigned_word(integer_promotion_type(g_last_expression_type));
    size_t body_end = scan_switch_body(body_start, natural, values, ends, labels, &count,
                                       &default_label, &has_default);

    int end_label = ++g_label_counter;

    /* Dispatch: r0 holds the controlling value. */
    for (int k = 0; k < count; ++k) {
        const int64_t limit=INT64_C(3812798742493),radix=INT64_C(7625597484987);
        int64_t low=values[k],high=ends[k];
        /* A natural interval may straddle the balanced representation cut. */
        if(low<=limit && high>limit) {
            emit_case_range(out,low,limit,labels[k]);
            low=limit+1;
        }
        if(low>limit) { low-=radix;high-=radix; }
        emit_case_range(out,low,high,labels[k]);
    }
    fprintf(out, K3_LOCAL_JUMP, has_default ? default_label : end_label);

    /* Bodies, with labels at the case/default markers. */
    loop_push(end_label, -1);
    g_token_pos = body_start;
    int k = 0;
    bool tail_falls=true;
    while (g_token_pos < body_end) {
        if (cur_tok()->type == TOK_CASE) {
            tail_falls=true;
            advance_tok();
            (void)parse_const_int("case label");
            if(match_tok(TOK_ELLIPSIS)) (void)parse_const_int("case upper bound");
            expect_tok(TOK_COLON, "':' after case label");
            fprintf(out, ".L%d:\n", labels[k++]);
        } else if (cur_tok()->type == TOK_DEFAULT) {
            tail_falls=true;
            advance_tok();
            expect_tok(TOK_COLON, "':' after default");
            fprintf(out, ".L%d:\n", default_label);
        } else {
            int prior_labels=g_label_definitions;
            parse_statement(out,false);
            tail_falls=(tail_falls || prior_labels!=g_label_definitions) && g_last_statement_falls;
        }
    }
    bool falls=!has_default || tail_falls || g_has_break[g_loop_depth-1];
    loop_pop();
    expect_tok(TOK_RBRACE, "'}' after switch body");
    fprintf(out, ".L%d:\n", end_label);
    g_local_count=saved_locals;g_frame_words=saved_words;g_scope_local_start=saved_scope;
    g_alias_count=saved_aliases;g_enum_value_count=saved_enums;
    return falls;
}

/* Even when the condition is constant, type-check both arms and keep
 * any arm with an independent goto entry. A switch owns its case labels
 * and is parsed as a unit. Do not discard code with source labels. */
static void parse_if_arm(FILE *out,bool inactive)
{
    if(!inactive) { parse_statement(out,false);return; }
    int labels=g_label_definitions;
    size_t first=g_call_count;
    FILE *stage=compiler_stage();
    parse_statement(stage,false);
    if(labels!=g_label_definitions) compiler_copy_stage(out,stage);
    else { mark_unevaluated_calls(first);close_compiler_stage(stage); }
}

static void parse_statement(FILE *out,bool block_item)
{
    bool falls=true;
    parse_statement_labels(out);
    if(match_tok(TOK_GOTO)) {
        token *label=cur_tok();
        expect_tok(TOK_IDENT,"label after goto");
        expect_tok(TOK_SEMI,"';' after goto");
        fprintf(out,K3_LOCAL_JUMP,jump_label(label->text,false));
        g_last_statement_falls=false;
        return;
    }
    if (cur_tok()->type==TOK_STATIC) {
        parse_static_local(out);
        g_last_statement_falls=true;
        return;
    }
    if (parse_static_assertion_if_present()) {
        /* Checked during parsing; no runtime instruction. */
    } else if (match_tok(TOK_ASM)) {
        parse_native_asm(out);
    } else if (match_tok(TOK_SWITCH)) {
        falls=parse_switch(out);
    } else if (match_tok(TOK_IF)) {
        int lbl_else = ++g_label_counter;
        int lbl_end = ++g_label_counter;

        expect_tok(TOK_LPAREN, "'(' after if");
        int known=-1;
        bool unlikely=parse_condition(out,NULL,lbl_else,false,&known);
        expect_tok(TOK_RPAREN, "')' after if condition");

        /* Keep the predicted path first. Parse both arms in source order. */
        FILE *then_code=unlikely ? compiler_stage() : out;
        parse_if_arm(then_code,known==0);
        bool then_falls=g_last_statement_falls;
        if(unlikely) {
            bool else_falls=true;
            if(match_tok(TOK_ELSE)) {
                parse_statement(out,false);
                else_falls=g_last_statement_falls;
                falls=then_falls || else_falls;
            }
            if(else_falls) fprintf(out,K3_LOCAL_JUMP,lbl_end);
            fprintf(out,".L%d:\n",lbl_else);
            compiler_copy_stage(out,then_code);
            fprintf(out,".L%d:\n",lbl_end);
        } else if (match_tok(TOK_ELSE)) {
            if(then_falls) fprintf(out, K3_LOCAL_JUMP, lbl_end);
            fprintf(out, ".L%d:\n", lbl_else);
            parse_if_arm(out,known==1);
            falls=then_falls || g_last_statement_falls;
            fprintf(out, ".L%d:\n", lbl_end);
        } else {
            fprintf(out, ".L%d:\n", lbl_else);
        }
    } else if (match_tok(TOK_DO)) {
        int lbl_body = ++g_label_counter;
        int lbl_cond = ++g_label_counter;
        int lbl_end = ++g_label_counter;

        fprintf(out, ".L%d:\n", lbl_body);
        loop_push(lbl_end, lbl_cond);
        parse_statement(out,false);
        bool reaches_test=g_last_statement_falls || g_has_continue[g_loop_depth-1];
        falls=g_has_break[g_loop_depth-1];
        loop_pop();

        fprintf(out, ".L%d:\n", lbl_cond);
        expect_tok(TOK_WHILE, "'while' after do body");
        expect_tok(TOK_LPAREN, "'(' after do-while");
        bool forever;
        parse_condition(out,&forever,lbl_body,true,NULL);
        falls=falls || (reaches_test && !forever);
        expect_tok(TOK_RPAREN, "')' after do-while condition");
        expect_tok(TOK_SEMI, "';' after do-while");
        fprintf(out, ".L%d:\n", lbl_end);
    } else if (match_tok(TOK_WHILE)) {
        int lbl_loop = ++g_label_counter;
        int lbl_end = ++g_label_counter;

        fprintf(out, ".L%d:\n", lbl_loop);
        expect_tok(TOK_LPAREN, "'(' after while");
        bool forever;
        parse_condition(out,&forever,lbl_end,false,NULL);
        expect_tok(TOK_RPAREN, "')' after while condition");

        loop_push(lbl_end, lbl_loop);
        parse_statement(out,false);
        falls=!forever || g_has_break[g_loop_depth-1];
        loop_pop();
        fprintf(out, K3_LOCAL_JUMP, lbl_loop);
        fprintf(out, ".L%d:\n", lbl_end);
    } else if (match_tok(TOK_FOR)) {
        size_t saved_locals=g_local_count,saved_words=g_frame_words,saved_scope=g_scope_local_start;
        int saved_aliases=g_alias_count,saved_enums=g_enum_value_count;
        g_scope_local_start=g_local_count;
        int lbl_loop = ++g_label_counter;
        int lbl_end = ++g_label_counter;

        expect_tok(TOK_LPAREN, "'(' after for");

        /* Initializer: declaration, expression or empty */
        if (auto_declaration() || is_type_start()) {
            parse_declaration(out,true);
        } else {
            if (cur_tok()->type != TOK_SEMI) {
                parse_discarded_expression(out);
            }
            expect_tok(TOK_SEMI, "';' after for initializer");
        }

        fprintf(out, ".L%d:\n", lbl_loop);

        bool forever=true;
        /* Condition: expression or empty (always true) */
        if (cur_tok()->type != TOK_SEMI) {
            parse_condition(out,&forever,lbl_end,false,NULL);
        }
        expect_tok(TOK_SEMI, "';' after for condition");

        /* Remember the step tokens so they can be emitted after the body. */
        size_t step_start = g_token_pos;
        int depth = 0;
        while (cur_tok()->type != TOK_EOF) {
            if (cur_tok()->type == TOK_LPAREN) {
                depth++;
            } else if (cur_tok()->type == TOK_RPAREN) {
                if (depth == 0) break;
                depth--;
            }
            advance_tok();
        }
        size_t step_end = g_token_pos;
        expect_tok(TOK_RPAREN, "')' after for step");

        int lbl_cont = ++g_label_counter;
        loop_push(lbl_end, lbl_cont);
        parse_statement(out,false);
        falls=!forever || g_has_break[g_loop_depth-1];
        loop_pop();

        /* Emit the step expression by rewinding to its tokens.  `continue`
         * jumps here so the step still runs. */
        fprintf(out, ".L%d:\n", lbl_cont);
        size_t after_body = g_token_pos;
        g_token_pos = step_start;
        if (step_start != step_end) {
            parse_discarded_expression(out);
        }
        g_token_pos = after_body;

        fprintf(out, K3_LOCAL_JUMP, lbl_loop);
        fprintf(out, ".L%d:\n", lbl_end);
        emit_cleanups(out,saved_locals);
        g_local_count=saved_locals;g_frame_words=saved_words;g_scope_local_start=saved_scope;
        g_alias_count=saved_aliases;g_enum_value_count=saved_enums;
    } else if (match_tok(TOK_BREAK)) {
        expect_tok(TOK_SEMI, "';' after break");
        if (g_loop_depth == 0) {
            fprintf(stderr, "k3cc:%d: error: 'break' outside of a loop\n",
                    cur_tok()->line);
            exit(1);
        }
        g_has_break[g_loop_depth-1]=true;
        emit_cleanups(out,g_loop_locals[g_loop_depth-1]);
        emit_control_stack_restore(out,g_loop_markers[g_loop_depth-1]);
        fprintf(out, K3_LOCAL_JUMP, g_break_labels[g_loop_depth - 1]);
    } else if (match_tok(TOK_CONTINUE)) {
        expect_tok(TOK_SEMI, "';' after continue");
        int frame = -1;
        for (int k = (int)g_loop_depth - 1; k >= 0; --k) {
            if (g_continue_labels[k] >= 0) {
                frame = k;
                break;
            }
        }
        if (frame < 0) {
            fprintf(stderr, "k3cc:%d: error: 'continue' outside of a loop\n",
                    cur_tok()->line);
            exit(1);
        }
        g_has_continue[frame]=true;
        emit_cleanups(out,g_loop_locals[frame]);
        emit_control_stack_restore(out,g_loop_markers[frame]);
        fprintf(out, K3_LOCAL_JUMP, g_continue_labels[frame]);
    } else if (match_tok(TOK_RETURN)) {
        if(g_current_noreturn) type_error("return statement in noreturn function");
        falls=false;
        if(g_types[g_current_return_type].kind==TY_STRUCT) {
            reset_expression_arena();
            int node=parse_comma_node();
            record_source(out,g_current_return_type,node);
            int slot=2+(g_current_named_count>4 ? g_current_named_count-4 : 0);
            fprintf(out,"    mov r2, r3\n    addi r2, #%d\n    load r2, [r2]\n",slot);
            emit_record_copy(out,g_current_return_type);
        } else if (cur_tok()->type != TOK_SEMI) {
            parse_expression(out);
            if (!type_assignable(g_current_return_type,g_last_expression_type))
                type_error("incompatible return value");
            emit_conversion(out,g_current_return_type);
        } else if (g_types[g_current_return_type].kind!=TY_VOID) type_error("non-void return requires a value");
        expect_tok(TOK_SEMI, "';' after return");
        emit_cleanups(out,0);
        if(g_forcing_inline) fprintf(out,"    jmp .Lexit%d\n",g_frame_label);
        else emit_function_return(out);
    } else if (auto_declaration() || is_type_start() || cur_tok()->type==TOK_TYPEDEF) {
        parse_declaration(out,block_item);
    } else if (match_tok(TOK_SEMI)) {
        /* Empty loop bodies and statements have no effect. */
    } else if (cur_tok()->type == TOK_LBRACE) {
        parse_block(out);falls=g_last_statement_falls;
    } else {
        /* Expression statement */
        parse_discarded_expression(out);
        falls=!g_expression_noreturn;
        expect_tok(TOK_SEMI, "';' after expression");
    }
    g_last_statement_falls=falls;
}

static void parse_block(FILE *out)
{
    size_t saved_locals = g_local_count;
    size_t saved_words = g_frame_words;
    size_t saved_scope=g_scope_local_start;
    g_scope_local_start=g_block_depth++ ? g_local_count : 0;
    int saved_aliases = g_alias_count;
    int saved_enum_values = g_enum_value_count;

    bool falls=true;
    expect_tok(TOK_LBRACE, "'{' to start block");
    int first=g_target_count,count=declare_local_labels();
    while (cur_tok()->type != TOK_RBRACE && cur_tok()->type != TOK_EOF) {
        int prior_labels=g_label_definitions;
        parse_statement(out,true);
        falls=(falls || prior_labels!=g_label_definitions) && g_last_statement_falls;
    }
    expect_tok(TOK_RBRACE, "'}' to end block");
    expire_local_labels(first,count);
    if(falls) emit_cleanups(out,saved_locals);
    diagnose_locals(saved_locals);g_last_statement_falls=falls;

    /* Block scoping: release the locals declared in this block. */
    g_scope_local_start=saved_scope;g_block_depth--;
    g_local_count = saved_locals;
    g_frame_words = saved_words;
    g_alias_count = saved_aliases;
    g_enum_value_count = saved_enum_values;
}

/* Ordinary code, inline providers and compiler helpers already share .text.
 * A grouped data request similarly emits each storage class just once,
 * including read-only objects following a string literal pool. */
#define SETUP_SECTION 11
static void emit_data_section(FILE *out, int kind)
{
    static const char *const names[]={".rodata",".data",".bss",".init.data",".data..once",".data..init_thread_info",".init.rodata",".k3.linux.notes",".modinfo",".ref.data","__param",".init.setup"};
    static int last=-1;
    if(g_group_data && last==kind) return;
    fprintf(out,".section %s\n",kind<=SETUP_SECTION ? names[kind] :
            kind<=SETUP_SECTION+K3_INITCALL_COUNT ? k3_initcall_names[kind-SETUP_SECTION] :
            k3_class_names[kind-SETUP_SECTION-K3_INITCALL_COUNT]);
    last=kind;
}

static void emit_literal_pool(FILE *out)
{
    /* String literals (null-terminated) for puts(). */
    if (g_string_count > 0) {
        bool emitted=false;
        fprintf(out, "; --- string literals ---\n");
        for (int i = 0; i < g_string_count; ++i) {
            /* Tokens used only for diagnostics, function attributes or
             * array initialization need no standalone addressable copy. */
            if(g_section_literal[i] || (g_sections && !g_addressed_literal[i])) continue;
            if(g_sections && !emitted) fprintf(out,".section .k3.literals\n");
            emitted=true;
            fprintf(out, "__str_%d:\n", i);
            for(int c=0;c<g_string_lengths[i];c++)
                fprintf(out,"    .word %lld\n",(long long)g_string_values[i][c]);
            fprintf(out,"    .word 0\n");
        }
        fprintf(out, "\n");
    }
}

/* Parse Functions and Globals */
static void parse_program(FILE *out, const char *src, const char *basedir)
{
    if(g_sections) fprintf(out,".section .text\n");
    /* Entry point jump to main */
    fprintf(out, "; Generated by k3cc (K-Three C Compiler)\n");
    fprintf(out, "; Native C ABI t27-word-v1: object sizes and alignments are word units.\n");
    if (!g_no_startup) {
        if (g_link_symbols) fprintf(out, ".global _start\n.extern fn_main\n_start:\n");
        fprintf(out, "    li r7, #%lld\n", (long long)g_stack_value);
        fprintf(out, "    call fn_main\n");
        fprintf(out, "    halt\n\n");
    }

    lex(src, basedir);
    while (cur_tok()->type != TOK_EOF) parse_external_declaration(out);
    for(size_t i=0;i<g_global_count;i++)
        if(g_global_weak[i] && g_global_external[i])
            type_error("weak data requires a definition in this translation unit");
    for(size_t i=0;i<g_global_count;i++)
        if(g_global_internal[i] && g_global_external[i])
            type_error("incomplete static array requires a definition in this translation unit");
    /* Standalone assembly cannot import an unresolved array extent. */
    if(!g_link_symbols) for(size_t i=0;i<g_global_count;i++) {
        native_type type=g_types[g_global_types[i]];
        /* Only a closed image can prove an uninitialized callback stays
         * null. Any non-call use might assign it or let its address escape. */
        if(g_global_invocations[i] && g_global_invocations[i]==g_global_uses[i] &&
           !g_global_external[i] && !g_global_references[i][0] && !g_global_values[i])
            type_error(g_global_record_callback[i] ?
                "null callback target for aggregate function pointer calling convention" :
                "null function pointer call");
        if(g_global_external[i] && type.kind==TY_ARRAY && !type.count)
            type_error("incomplete external array requires a definition or --link-symbols");
    }
    for(size_t i=0;i<g_global_count;i++) {
        if(g_global_internal[i] && !g_global_used[i] && !g_global_external[i]) {
            char detail[160];
            snprintf(detail,sizeof(detail),"unused static variable '%s'",g_globals[i]);
            native_diagnostic("unused-variable",g_global_line[i],detail);
        }
    }
    FILE *private_code=NULL;
    emit_reachable_inlines(out,&private_code);
    /* Keep the private arithmetic closure together. Its only non-C
     * dependency is the checked address helper below. */
    FILE *uword=g_sections && g_unsigned_ops ? compiler_stage() : NULL;
    if(g_unsigned_ops) append_unsigned_runtime(uword ? uword : out);
    /* Signed division and the trit lattice have no unsigned-runtime
     * dependencies. Pool their private relocations independently. */
    FILE *text=out;
    FILE *arith=g_sections && (g_uses_lattice || g_uses_divmod || g_project_u9 || g_project_u18) ? compiler_stage() : NULL;
    if(arith) out=arith;
    /* Sectioned units share the natural narrow projections. The private
     * leaf uses r5 for both return PC and scratch, preserving live lvalue
     * addresses, argument registers and the caller's C link. */
    for(int width=9;width<=18;width+=9) {
        if(!(width==9 ? g_project_u9 : g_project_u18)) continue;
        fprintf(out,"__k3_project_u%d:\n    push r5\n",width);
        emit_projection(out,width,true);
        fputs("    pop r5\n    jmp r5\n",out);
    }
    if(g_uses_lattice) fputs(
        "__k3_lattice:\n    push r5\n    push r3\n"
        "    push r6\n"
        "    push r2\n"
        "    ldi r2, #27\n"
        "    ldi r3, #0\n"
        "    ldi r4, #1\n"
        ".Llat_loop:\n"
        "    mov r5, r0\n"
        "    shri r5, #1\n"
        "    push r5\n"
        "    shli r5, #1\n"
        "    sub r0, r0, r5\n"
        "    mov r5, r1\n"
        "    shri r5, #1\n"
        "    push r5\n"
        "    shli r5, #1\n"
        "    sub r1, r1, r5\n"
        "    cmp r6, r0, r1\n"
        "    mov r5, r7\n"
        "    addi r5, #2\n"
        "    load r5, [r5]\n"
        "    brz r5, .Llat_min\n"
        "    brn r6, .Llat_take_b\n"
        "    jmp .Llat_acc\n"
        ".Llat_min:\n"
        "    brp r6, .Llat_take_b\n"
        "    jmp .Llat_acc\n"
        ".Llat_take_b:\n"
        "    mov r0, r1\n"
        ".Llat_acc:\n"
        "    brn r0, .Llat_sub\n"
        "    brz r0, .Llat_digit_done\n"
        "    add r3, r3, r4\n"
        "    jmp .Llat_digit_done\n"
        ".Llat_sub:\n"
        "    sub r3, r3, r4\n"
        ".Llat_digit_done:\n"
        "    pop r1\n"
        "    pop r0\n"
        "    addi r2, #-1\n"
        "    brz r2, .Llat_done\n"
        "    shli r4, #1\n"
        "    jmp .Llat_loop\n"
        ".Llat_done:\n"
        "    pop r2\n"
        "    pop r6\n"
        "    mov r0, r3\n"
        "    pop r3\n    pop r5\n    jmp r5\n"
        ,out);

    /* Signed division/modulo helper, emitted only when used.
     *
     * Ternary long division by shifted subtraction.  The naive repeated-
     * subtraction loop is O(dividend), which is unusable for 27-trit words;
     * this version builds the powers b*3^k and 3^k on the stack (O(trits))
     * and then subtracts them from the largest down.  r0/r1 hold the
     * dividend/divisor, r3 the quotient, r4 the remainder; r2 and r5 are
     * scratch. Save the frame and continuation, leaving r6 untouched. */
    if (g_uses_divmod) {
        fprintf(out, "; __k3_divmod: r0 = r0 / r1, r1 = r0 %% r1 (toward zero)\n");
        fprintf(out, "; Ternary long division: O(trits) shifted subtraction.\n");
        fprintf(out, "__k3_divmod:\n");
        fprintf(out, "    brnz r1, .Ldiv_go\n");
        fprintf(out, "    ldi r0, #0\n");
        fprintf(out, "    ldi r1, #0\n");
        fprintf(out, "    jmp r5\n");
        fprintf(out, ".Ldiv_go:\n    push r5\n    push r3\n");
        /* Save sign(a) then sign(b) on the stack. */
        fprintf(out, "    mov r2, r0\n");
        fprintf(out, "    cmpi r2, #0\n");
        fprintf(out, "    push r2\n");
        fprintf(out, "    mov r2, r1\n");
        fprintf(out, "    cmpi r2, #0\n");
        fprintf(out, "    push r2\n");
        /* Work with magnitudes. */
        fprintf(out, "    brn r0, .Ldiv_nega\n");
        fprintf(out, "    jmp .Ldiv_absa\n");
        fprintf(out, ".Ldiv_nega:\n");
        fprintf(out, "    neg r0, r0\n");
        fprintf(out, ".Ldiv_absa:\n");
        fprintf(out, "    brn r1, .Ldiv_negb\n");
        fprintf(out, "    jmp .Ldiv_absb\n");
        fprintf(out, ".Ldiv_negb:\n");
        fprintf(out, "    neg r1, r1\n");
        fprintf(out, ".Ldiv_absb:\n");
        /* p = b, d = 1; push (d, p) for each power that still fits. */
        fprintf(out, "    mov r2, r1\n");
        fprintf(out, "    ldi r4, #1\n");
        fprintf(out, "    push r4\n");
        fprintf(out, "    push r2\n");
        /* floor(K3_WORD_MAX / 3): p*3 cannot overflow while p <= this. */
        fprintf(out, "    li r1, #1270932914164\n");
        fprintf(out, ".Ldiv_grow:\n");
        fprintf(out, "    cmp r3, r2, r1\n");
        fprintf(out, "    brp r3, .Ldiv_build\n");
        fprintf(out, "    li r3, #3\n");
        fprintf(out, "    mul r5, r2, r3\n");
        fprintf(out, "    cmp r3, r5, r0\n");
        fprintf(out, "    brp r3, .Ldiv_build\n");
        fprintf(out, "    mov r2, r5\n");
        fprintf(out, "    li r3, #3\n");
        fprintf(out, "    mul r4, r4, r3\n");
        fprintf(out, "    push r4\n");
        fprintf(out, "    push r2\n");
        fprintf(out, "    jmp .Ldiv_grow\n");
        fprintf(out, ".Ldiv_build:\n");
        fprintf(out, "    ldi r3, #0\n");
        fprintf(out, ".Ldiv_loop:\n");
        fprintf(out, "    pop r2\n");
        fprintf(out, "    pop r4\n");
        fprintf(out, "    cmp r5, r0, r2\n");
        fprintf(out, "    brn r5, .Ldiv_skip1\n");
        fprintf(out, "    sub r0, r0, r2\n");
        fprintf(out, "    add r3, r3, r4\n");
        fprintf(out, "    cmp r5, r0, r2\n");
        fprintf(out, "    brn r5, .Ldiv_skip1\n");
        fprintf(out, "    sub r0, r0, r2\n");
        fprintf(out, "    add r3, r3, r4\n");
        fprintf(out, ".Ldiv_skip1:\n");
        fprintf(out, "    li r5, #1\n");
        fprintf(out, "    cmp r5, r4, r5\n");
        fprintf(out, "    brz r5, .Ldiv_done\n");
        fprintf(out, "    jmp .Ldiv_loop\n");
        fprintf(out, ".Ldiv_done:\n");
        fprintf(out, "    mov r4, r0\n");
        fprintf(out, "    mov r0, r3\n");
        fprintf(out, "    pop r1\n");
        fprintf(out, "    pop r5\n");
        /* Absolute JMP expands through r5. Keep sign(a) in r3 after the
         * quotient is moved out, including when code addresses encode <0. */
        fprintf(out, "    mov r3, r5\n");
        fprintf(out, "    mul r2, r5, r1\n");
        fprintf(out, "    brn r2, .Ldiv_negq\n");
        fprintf(out, "    jmp .Ldiv_qdone\n");
        fprintf(out, ".Ldiv_negq:\n");
        fprintf(out, "    neg r0, r0\n");
        fprintf(out, ".Ldiv_qdone:\n");
        fprintf(out, "    brn r3, .Ldiv_negrem\n");
        fprintf(out, "    jmp .Ldiv_remdone\n");
        fprintf(out, ".Ldiv_negrem:\n");
        fprintf(out, "    neg r4, r4\n");
        fprintf(out, ".Ldiv_remdone:\n");
        fprintf(out, "    mov r1, r4\n");
        fprintf(out, "    pop r3\n    pop r5\n    jmp r5\n\n");
    }

    out=text;
    /* Address formation is modulo 3^27; this does not change signed integer
     * arithmetic or validate out-of-object indices. Split same-sign overflow
     * into bounded operations so every intermediate fits a native T27 word.
     * r0/r1 are delta/base. r2/r4 are saved scratch; r3 is untouched. */
    if (g_uses_index_addr) {
        fprintf(uword ? uword : out,
            "\n__k3_index_addr:\n"
            "    push r2\n    push r4\n"
            "    brn r0, .Lidx_negative\n"
            "    li r2, #3812798742493\n"
            "    sub r2, r2, r0\n"
            "    cmp r4, r1, r2\n"
            "    brp r4, .Lidx_positive_wrap\n"
            "    add r1, r1, r0\n"
            "    brnz r0, .Lidx_done\n"
            ".Lidx_positive_wrap:\n"
            "    li r4, #3812798742493\n"
            "    sub r1, r1, r4\n"
            "    addi r1, #-1\n"
            "    sub r1, r1, r2\n"
            "    brnz r0, .Lidx_done\n"
            ".Lidx_negative:\n"
            "    li r2, #-3812798742493\n"
            "    sub r2, r2, r0\n"
            "    cmp r4, r1, r2\n"
            "    brn r4, .Lidx_negative_wrap\n"
            "    add r1, r1, r0\n"
            "    brnz r0, .Lidx_done\n"
            ".Lidx_negative_wrap:\n"
            "    li r4, #3812798742493\n"
            "    add r1, r1, r4\n"
            "    addi r1, #1\n"
            "    sub r1, r1, r2\n"
            ".Lidx_done:\n"
            "    pop r4\n    pop r2\n    jmp r5\n\n");
    }

    if(g_cold_code) {
        compiler_copy_stage(out,g_cold_code);
        g_cold_code=NULL;
    }
    if(g_ref_code) {
        fprintf(out,".section .ref.text\n");
        compiler_copy_stage(out,g_ref_code);
        g_ref_code=NULL;
    }
    if(g_init_code) {
        fprintf(out,".section .init.text\n");
        compiler_copy_stage(out,g_init_code);
        g_init_code=NULL;
    }
    /* Data section for global variables (emitted after all code so that the
     * instruction stream is never interrupted by data words). */
    if (g_global_count > 0) {
        fprintf(out, "; --- global variables ---\n");
        for(int section=0;section<(g_sections ? SETUP_SECTION+1+K3_INITCALL_COUNT+K3_CLASS_COUNT : 1);section++)
        for (size_t g = 0; g < g_global_count; ++g) {
            if (g_global_external[g]) continue;
            if(g_sections) {
                int type=g_global_types[g];while(g_types[type].kind==TY_ARRAY) type=g_types[type].base;
                bool readonly=(g_types[type].qualifiers&T_CONST)!=0;
                bool zero=g_global_values[g]==0 && !g_global_references[g][0];
                for(int i=0;i<g_global_init_counts[g];i++) {
                    size_t at=g_global_init_start[g]+(size_t)i;
                    if(g_init_pool[at]!=0 || g_init_references[at][0]) zero=false;
                }
                int kind=g_sched_class[g] ? SETUP_SECTION+K3_INITCALL_COUNT+g_sched_class[g] :
                         g_initcall[g] ? SETUP_SECTION+g_initcall[g] : g_setup[g] ? SETUP_SECTION :
                         g_param[g] ? 10 : g_explicit_data[g]==DATA_REFERENCE ? 9 :
                         g_modinfo[g] ? 8 : g_linux_notes[g] ? 7 : g_init_rodata[g] ? 6 : g_initial_thread[g] ? 5 :
                         g_once_data[g] ? 4 : g_init_data[g] ? 3 :
                         g_explicit_data[g] ? 1 : readonly ? 0 : zero ? 2 : 1;
                if(kind!=section) continue;
                emit_data_section(out,kind);
            }
            if (g_link_symbols && !g_global_internal[g])
                fprintf(out, "%s g_%s\n", g_global_weak[g] ? ".weak" : ".global", g_globals[g]);
            if(g_global_sizes[g]==0) fprintf(out,"g_%s: .space 0\n",g_globals[g]);
            else if (g_global_references[g][0]) {
                fprintf(out,"g_%s: .word %s%s%+lld%s\n",g_globals[g],g_wrap_pointers ? "wrap(" : "",g_global_references[g],(long long)g_global_values[g],g_wrap_pointers ? ")" : "");
            } else if (g_global_is_array[g] || g_global_sizes[g] > 1 || g_global_init_counts[g] > 0) {
                int n = g_global_init_counts[g];
                if (n == 0) {
                    fprintf(out, "g_%s: .space %d\n",
                            g_globals[g], g_global_sizes[g]);
                } else {
                    fprintf(out, "g_%s:\n", g_globals[g]);
                    int cursor=0;
                    for (int i = 0; i < n; ++i) {
                        size_t offset=g_global_init_start[g]+(size_t)i;
                        if(g_sparse_init[g]) {
                            offset=g_sparse_order[offset];
                            int next=g_sparse_offset[offset];
                            if(next>cursor) fprintf(out,"    .space %d\n",next-cursor);
                            cursor=next;
                        }
                        cursor++;
                        if(g_init_references[offset][0]) fprintf(out,"    .word %s%s%+lld%s\n",g_wrap_pointers ? "wrap(" : "",g_init_references[offset],(long long)g_init_pool[offset],g_wrap_pointers ? ")" : "");
                        else fprintf(out,"    .word %lld\n",(long long)g_init_pool[offset]);
                    }
                    if (cursor < g_global_sizes[g]) {
                        fprintf(out, "    .space %d\n",
                                g_global_sizes[g] - cursor);
                    }
                }
            } else {
                fprintf(out, "g_%s: .word %lld\n",
                        g_globals[g], (long long)g_global_values[g]);
            }
        }
        fprintf(out, "\n");
    }

    if(private_code) {
        fprintf(out,".section .k3.private\n");
        compiler_copy_stage(out,private_code);
    }
    if(g_sections) emit_literal_pool(out);
    if(uword) {
        fprintf(out,".section .k3.uword\n");
        compiler_copy_stage(out,uword);
    }
    if(arith) {
        fprintf(out,".section .k3.arith\n");
        compiler_copy_stage(out,arith);
    }
    if(g_cpuidle_code) {
        fprintf(out,".section .cpuidle.text\n");
        compiler_copy_stage(out,g_cpuidle_code);
        g_cpuidle_code=NULL;
    }
    if(g_softirq_code) {
        fprintf(out,".section .softirqentry.text\n");
        compiler_copy_stage(out,g_softirq_code);
        g_softirq_code=NULL;
    }
    if(g_sched_code) {
        fprintf(out,".section .sched.text\n");
        compiler_copy_stage(out,g_sched_code);
        g_sched_code=NULL;
    }
    if(g_noinstr_code) {
        fprintf(out,".section .noinstr.text\n");
        compiler_copy_stage(out,g_noinstr_code);
        g_noinstr_code=NULL;
    }
    if(!g_sections) emit_literal_pool(out);

}

int main(int argc, char **argv)
{
    const char *in_path = NULL;
    const char *out_path = NULL;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strncmp(argv[i], "-W",2)==0) {
            if(!warning_option(argv[i])) { fprintf(stderr,"k3cc: error: unsupported native diagnostic option: %s\n",argv[i]);return 1; }
        } else if (strcmp(argv[i], "--gnu-void-arithmetic") == 0) {
            g_gnu_void_arithmetic=true;
        } else if (strcmp(argv[i], "-fverbose-asm") == 0) {
            g_verbose_asm=true;
        } else if (strcmp(argv[i], "-fno-strict-overflow") == 0) {
            g_wrap_signed=true;g_wrap_pointers=true;
        } else if (strcmp(argv[i], "-fstrict-overflow") == 0) {
            g_wrap_signed=false;g_wrap_pointers=false;
        } else if (strcmp(argv[i], "-fwrapv") == 0) {
            g_wrap_signed=true;
        } else if (strcmp(argv[i], "-fno-wrapv") == 0) {
            g_wrap_signed=false;
        } else if (strcmp(argv[i], "-fwrapv-pointer") == 0) {
            g_wrap_pointers=true;
        } else if (strcmp(argv[i], "-fno-wrapv-pointer") == 0) {
            g_wrap_pointers=false;
        } else if (strcmp(argv[i], "-fno-function-sections") == 0) {
            g_group_functions=true;
        } else if (strcmp(argv[i], "-fno-data-sections") == 0) {
            g_group_data=true;
        } else if (strcmp(argv[i], "-ffunction-sections") == 0 || strcmp(argv[i], "-fdata-sections") == 0) {
            fprintf(stderr,"k3cc: error: per-symbol sections are unsupported: %s\n",argv[i]);return 1;
        } else if (strcmp(argv[i], "--sections") == 0) {
            g_sections=true;
        } else if (strcmp(argv[i], "--no-startup") == 0) {
            g_no_startup = true;
        } else if (strcmp(argv[i], "--link-symbols") == 0) {
            g_link_symbols = true;
        } else if (strcmp(argv[i], "--u32-runtime") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--u32-runtime requires an assembly library path\n");
                return 1;
            }
            g_u32_runtime_path = argv[++i];
        } else if (strcmp(argv[i], "--stack") == 0 && i + 1 < argc) {
            const char *arg = argv[++i]; char *end;
            errno = 0; uint64_t address = strtoull(arg, &end, 10);
            if (*arg == '-' || end == arg || *end || errno || address >= UINT64_C(7625597484987)) {
                fprintf(stderr, "invalid logical stack address\n"); return 1;
            }
            g_stack_value = address <= UINT64_C(3812798742493) ? (int64_t)address :
                (int64_t)address - INT64_C(7625597484987);
        } else if (in_path == NULL) {
            in_path = argv[i];
        }
    }

    if((g_sections || g_group_functions || g_group_data) && g_u32_runtime_path) {
        fprintf(stderr,"k3cc: error: external assembly runtime lacks a native section contract\n");return 1;
    }

    if (in_path == NULL) {
        fprintf(stderr, "usage: k3cc <source.c> [--stack ADDRESS] [--no-startup] [--link-symbols] [--u32-runtime PATH] [-o output.s]\n");
        return 1;
    }

    FILE *fin = fopen(in_path, "rb");
    if (!fin) {
        perror(in_path);
        return 1;
    }

    long sz;
    if (fseek(fin, 0, SEEK_END) != 0 || (sz = ftell(fin)) < 0 ||
        (uintmax_t)sz > SIZE_MAX - 1 || fseek(fin, 0, SEEK_SET) != 0) {
        fprintf(stderr, "%s: cannot determine source size\n", in_path);
        fclose(fin);
        return 1;
    }

    char *src = (char *)malloc((size_t)sz + 1);
    if (!src) {
        fclose(fin);
        return 1;
    }
    if (fread(src, 1, (size_t)sz, fin) != (size_t)sz) {
        perror("fread");
        free(src);
        fclose(fin);
        return 1;
    }
    src[(size_t)sz] = '\0';
    fclose(fin);
    if (memchr(src, '\0', (size_t)sz)) {
        fprintf(stderr, "%s: embedded NUL in source\n", in_path);
        free(src);
        return 1;
    }

    char basedir[1024];
    strncpy(basedir, in_path, sizeof(basedir) - 1);
    basedir[sizeof(basedir) - 1] = '\0';
    char *slash = strrchr(basedir, '/');
    if (slash) *slash = '\0'; else basedir[0] = '\0';

    if (atexit(close_compiler_files) != 0 || atexit(free_type_names) != 0) { free(src); return 1; }
    g_source = src;
    if (!prepare_section_types()) {
        fprintf(stderr, "k3cc: cannot allocate native type table\n");
        return 1;
    }
    if (g_u32_runtime_path) {
        g_u32_runtime_file = fopen(g_u32_runtime_path, "rb");
        if (!g_u32_runtime_file) {
            fprintf(stderr, "cannot open u32 runtime: %s\n", g_u32_runtime_path);
            return 1;
        }
    }

    /* Stage all output until parsing, declaration/call checks and runtime
     * reading succeed. Semantic failures must not truncate an existing file. */
    g_codegen_file = compiler_temporary_file();
    if (!g_codegen_file) { fprintf(stderr, "k3cc: cannot stage assembly output: %s\n",strerror(errno)); return 1; }
    parse_program(g_codegen_file, src, basedir);
    free(g_source);
    g_source = NULL;
    validate_calls();
    if(g_diagnostic_errors) return 1;
    bool failed = false;
    if (g_uses_u32) {
        char chunk[4096]; size_t count;
        fputs("\n; --- native unsigned-32 runtime ---\n", g_codegen_file);
        while ((count = fread(chunk, 1, sizeof(chunk), g_u32_runtime_file)) != 0) {
            if (fwrite(chunk, 1, count, g_codegen_file) != count) { failed = true; break; }
        }
        if (ferror(g_u32_runtime_file)) failed = true;
    }
    if (g_u32_runtime_file) {
        if (fclose(g_u32_runtime_file) != 0) failed = true;
        g_u32_runtime_file = NULL;
    }
    if (ferror(g_codegen_file) || fflush(g_codegen_file) != 0 ||
        fseek(g_codegen_file, 0, SEEK_SET) != 0) failed = true;
    if (failed) { fprintf(stderr, "k3cc: staged output/runtime I/O failed\n"); return 1; }

    FILE *fout = out_path ? fopen(out_path, "w") : stdout;
    if (!fout) { perror(out_path); return 1; }
    char chunk[4096]; size_t count;
    while ((count = fread(chunk, 1, sizeof(chunk), g_codegen_file)) != 0) {
        if (fwrite(chunk, 1, count, fout) != count) { failed = true; break; }
    }
    if (ferror(g_codegen_file)) failed = true;
    if (fclose(g_codegen_file) != 0) failed = true;
    g_codegen_file = NULL;
    if (out_path) { if (fclose(fout) != 0) failed = true; }
    else if (fflush(fout) != 0) failed = true;
    if (failed) fprintf(stderr, "k3cc: output/runtime I/O failed\n");
    return failed ? 1 : 0;
}
