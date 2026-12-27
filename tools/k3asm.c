/*
 * k3asm - assembler for the K-Three ISA v1 (extended).
 *
 * Directives:
 *   .word N           emit one 27-trit word with value N
 *   .string "..."     emit null-terminated ASCII string words
 *   .ascii "..."      emit ASCII string words without null terminator
 *   .space N          emit N zero words (.zero N is an alias)
 *   .equ NAME, VAL    define a symbolic constant (.set also accepts a prior label in object mode)
 *   .include "path"   include another assembly source file
 *
 * Literals:
 *   #123 / -45        decimal signed integer
 *   'c' / '\n'        ASCII character literal
 *   0t+0- / t+0-      balanced-ternary radix-3 literal
 *   symbol / label    equ constant or label address (in LI/branches)
 *
 * Pseudoinstructions:
 *   PUSH rx           ADDI r7, #-1; STORE rx, [r7]
 *   POP rx            LOAD rx, [r7]; ADDI r7, #1
 *   CALL target       load return PC into r6, jump to target
 *   RET               JMP r6
 *   CLR rx            LDI rx, #0
 *   INC rx            ADDI rx, #1
 *   DEC rx            ADDI rx, #-1
 */

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "image.h"
#include "k3cc_initcalls.inc"
#define K3_SECTION_LIMIT (18+K3_INITCALL_COUNT)
#include "isa.h"
#include "ternary.h"

#define K3_MAX_LABELS K3_IMAGE_MAX_WORDS /* tool resource bound, not ISA bound */
#define K3_MAX_EQUS K3_MAX_LABELS
#define K3_MAX_WORDS K3_IMAGE_MAX_WORDS
#define K3_MAX_OPERANDS 4
#define K3_MAX_INCLUDE_DEPTH 16

static FILE *g_list_file = NULL;
static uint64_t g_load_base = 0;
static uint64_t g_entry = 0;
static bool g_entry_set = false;
static bool g_object_mode = false;

typedef struct label {
    char name[64];
    int64_t addr;
} label_t;

typedef struct equ {
    char name[64];
    int64_t val;
} equ_t;

typedef struct declaration {
    char name[64];
    bool exported, external, weak;
} declaration_t;

typedef struct relocation {
    uint64_t offset;
    const char *type;
    char symbol[64];
    int64_t addend;
} relocation_t;

typedef struct instr {
    char mnem[16];
    char ops[K3_MAX_OPERANDS][128];
    int nops;
    char raw[1024];
    char include_path[1024];
    bool invalid;
} instr_t;

typedef struct assembler {
    const char *path;
    label_t *labels;
    size_t label_capacity;
    int nlabels;
    declaration_t *declarations;
    size_t ndeclarations, declaration_capacity;
    relocation_t *relocations;
    size_t nrelocations, relocation_capacity;
    uint64_t alignment;
    char section_names[K3_SECTION_LIMIT][32];
    int64_t section_offsets[K3_SECTION_LIMIT];
    int nsections;
    equ_t *equs;
    size_t equ_capacity;
    int nequs;
    bt_word *words;
    int64_t word_limit;
    int64_t nwords;
    int errors;
} assembler_t;

static void safe_strcpy(char *dst, const char *src, size_t cap)
{
    if (cap == 0) return;
    size_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static unsigned pow3u(unsigned e)
{
    unsigned p = 1;
    while (e-- > 0) {
        p *= 3u;
    }
    return p;
}

static void trim(char *s)
{
    size_t len = strlen(s);
    size_t start = 0;

    while (start < len && isspace((unsigned char)s[start])) {
        ++start;
    }
    if (start > 0) {
        memmove(s, s + start, len - start + 1);
    }
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
}

static void strip_comment(char *s)
{
    bool leading = true;
    bool in_str = false;

    for (size_t i = 0; s[i] != '\0'; ++i) {
        if (s[i] == '"' && (i == 0 || s[i - 1] != '\\')) {
            in_str = !in_str;
        }
        if (!in_str) {
            if (s[i] == ';') {
                s[i] = '\0';
                return;
            }
            if (s[i] == '/' && s[i + 1] == '/') {
                s[i] = '\0';
                return;
            }
            if (s[i] == '#' && leading) {
                s[i] = '\0';
                return;
            }
        }
        if (!isspace((unsigned char)s[i])) {
            leading = false;
        }
    }
}

static bool take_label(char *s, char *name, size_t name_size, char **rest)
{
    char *colon = strchr(s, ':');
    size_t len;

    if (colon == NULL) {
        return false;
    }
    for (char *p = s; p < colon; ++p) {
        if (isspace((unsigned char)*p)) {
            return false;
        }
    }
    len = (size_t)(colon - s);
    if (len == 0 || len >= name_size) {
        return false;
    }
    memcpy(name, s, len);
    name[len] = '\0';
    *rest = colon + 1;
    trim(*rest);
    return true;
}

static bool decode_quoted_string(const char *raw, char *out, size_t out_cap, size_t *out_len)
{
    if (raw == NULL) return false;
    const char *start = strchr(raw, '"');
    if (!start) return false;
    const char *p = start + 1;
    size_t len = 0;

    while (*p != '\0') {
        if (*p == '"') {
            ++p;
            while (isspace((unsigned char)*p)) ++p;
            if (*p || (out && len >= out_cap)) return false;
            if (out) out[len] = '\0';
            if (out_len) *out_len = len;
            return true;
        }
        char ch = *p++;
        if (ch == '\\') {
            if (*p == '\0') return false;
            switch (*p++) {
            case 'n': ch = '\n'; break;
            case 't': ch = '\t'; break;
            case 'r': ch = '\r'; break;
            case '0': ch = 0; break;
            case 'e': ch = 27; break;
            case '\\': ch = '\\'; break;
            case '"': ch = '"'; break;
            case '\'': ch = '\''; break;
            default: ch = *(p - 1); break;
            }
        }
        if (out && len + 1 < out_cap) {
            out[len] = ch;
        }
        len++;
    }
    return false;
}

static void tokenize(char *s, instr_t *out)
{
    memset(out, 0, sizeof(*out));
    safe_strcpy(out->raw, s, sizeof(out->raw));

    /* Check for string directives */
    char copy[1024];
    safe_strcpy(copy, s, sizeof(copy));
    char *first = strtok(copy, " \t");
    if (first != NULL) {
        char upper[32];
        size_t u = 0;
        for (; first[u] != '\0' && u + 1 < sizeof(upper); ++u) {
            upper[u] = (char)toupper((unsigned char)first[u]);
        }
        upper[u] = '\0';

        if (strcmp(upper, ".STRING") == 0 || strcmp(upper, ".ASCII") == 0 ||
            strcmp(upper, ".INCLUDE") == 0) {
            safe_strcpy(out->mnem, upper, sizeof(out->mnem));
            char str_buf[1024];
            size_t str_len = 0;
            const char *literal = s;
            while (isspace((unsigned char)*literal)) ++literal;
            while (*literal && !isspace((unsigned char)*literal)) ++literal;
            while (isspace((unsigned char)*literal)) ++literal;
            if (*literal != '"' || !decode_quoted_string(literal, str_buf, sizeof(str_buf), &str_len)) {
                out->invalid = true;
            } else if (strcmp(upper, ".INCLUDE") == 0) {
                if (!str_len || strlen(str_buf) != str_len) out->invalid = true;
                else safe_strcpy(out->include_path, str_buf, sizeof(out->include_path));
                out->nops = 1;
            } else {
                out->nops = 1;
            }
            return;
        }
    }

    const char *p = s;
    while (*p && (*p == ' ' || *p == '\t' || *p == ',')) p++;
    if (!*p) {
        return;
    }

    /* Extract mnemonic */
    size_t mlen = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != ',') {
        if (mlen + 1 < sizeof(out->mnem)) {
            out->mnem[mlen++] = (char)toupper((unsigned char)*p);
        } else {
            out->invalid = true;
        }
        p++;
    }
    out->mnem[mlen] = '\0';

    /* Consume every input character even after rejecting an overlong operand.
     * Quotes protect commas/spaces; backslash escapes the next quoted byte. */
    while (*p && out->nops < K3_MAX_OPERANDS) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p) break;
        char *dst = out->ops[out->nops];
        size_t length = 0;
        char quote = 0;
        while (*p && (quote || (*p != ' ' && *p != '\t' && *p != ','))) {
            char ch = *p++;
            if (length + 1 < sizeof(out->ops[0])) dst[length++] = ch;
            else out->invalid = true;
            if (quote) {
                if (ch == '\\' && *p) {
                    ch = *p++;
                    if (length + 1 < sizeof(out->ops[0])) dst[length++] = ch;
                    else out->invalid = true;
                } else if (ch == quote) quote = 0;
            } else if (ch == '\'' || ch == '"') quote = ch;
        }
        if (quote) out->invalid = true;
        dst[length] = '\0';
        ++out->nops;
    }
    while (*p == ' ' || *p == '\t' || *p == ',') ++p;
    if (*p) out->invalid = true;
}

static void report(assembler_t *as, int line, const char *msg)
{
    fprintf(stderr, "%s:%d: error: %s\n", as->path, line, msg);
    as->errors++;
}

static int find_label(const assembler_t *as, const char *name)
{
    for (int i = 0; i < as->nlabels; ++i) {
        if (strcmp(as->labels[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static bool object_symbol_valid(const char *name)
{
    if (!name[0] || strlen(name) > 63) return false;
    for (size_t i = 0; name[i]; ++i) {
        unsigned char c = (unsigned char)name[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            c == '_' || c == '.' || c == '$' || (i && c >= '0' && c <= '9')) continue;
        return false;
    }
    return true;
}

static int find_declaration(const assembler_t *as, const char *name)
{
    for (size_t i = 0; i < as->ndeclarations; ++i)
        if (strcmp(as->declarations[i].name, name) == 0) return (int)i;
    return -1;
}

static bool add_declaration(assembler_t *as, int line, const char *name, bool exported)
{
    if (!object_symbol_valid(name)) { report(as, line, "invalid linkage symbol"); return false; }
    int found = find_declaration(as, name);
    if (found < 0) {
        if (as->ndeclarations == K3_MAX_LABELS) { report(as, line, "too many linkage declarations"); return false; }
        if (as->ndeclarations == as->declaration_capacity) {
            size_t capacity = as->declaration_capacity ? as->declaration_capacity * 2 : 128;
            if (capacity > K3_MAX_LABELS) capacity = K3_MAX_LABELS;
            if (capacity > SIZE_MAX / sizeof(*as->declarations)) {
                report(as, line, "declaration allocation size overflow"); return false;
            }
            declaration_t *declarations = realloc(as->declarations, capacity * sizeof(*declarations));
            if (!declarations) { report(as, line, "cannot allocate declarations"); return false; }
            as->declarations = declarations; as->declaration_capacity = capacity;
        }
        found = (int)as->ndeclarations++;
        memset(&as->declarations[found], 0, sizeof(as->declarations[found]));
        safe_strcpy(as->declarations[found].name, name, sizeof(as->declarations[found].name));
    }
    if (exported) as->declarations[found].exported = true;
    else as->declarations[found].external = true;
    return true;
}

static bool add_relocation(assembler_t *as, int line, int64_t pc,
                           const char *type, const char *symbol, int64_t addend)
{
    if (!g_object_mode) return true;
    if (as->nrelocations == K3_MAX_WORDS * 2u) { report(as, line, "too many relocations"); return false; }
    if (as->nrelocations == as->relocation_capacity) {
        size_t capacity = as->relocation_capacity ? as->relocation_capacity * 2 : 128;
        if (capacity > K3_MAX_WORDS * 2u) capacity = K3_MAX_WORDS * 2u;
        if (capacity > SIZE_MAX / sizeof(*as->relocations)) {
            report(as, line, "relocation allocation size overflow"); return false;
        }
        relocation_t *relocations = realloc(as->relocations, capacity * sizeof(*relocations));
        if (!relocations) { report(as, line, "cannot allocate relocations"); return false; }
        as->relocations = relocations; as->relocation_capacity = capacity;
    }
    relocation_t *relocation = &as->relocations[as->nrelocations++];
    relocation->offset = (uint64_t)pc;
    relocation->type = type;
    safe_strcpy(relocation->symbol, symbol, sizeof(relocation->symbol));
    relocation->addend = addend;
    return true;
}

static void destroy_assembler(assembler_t *as)
{
    free(as->labels); free(as->declarations); free(as->relocations);
    free(as->equs);
    free(as->words);
}

/* A sectioned C unit can define a frame constant for every function.
 * Retain all definitions for pass two, or fail before emitting an image. */
static void add_equ(assembler_t *as, int line, const char *name, int64_t val)
{
    if (strlen(name) >= sizeof(as->equs[0].name)) {
        report(as, line, "constant name too long"); return;
    }
    if (as->nequs == K3_MAX_EQUS) { report(as, line, "too many constants"); return; }
    if ((size_t)as->nequs == as->equ_capacity) {
        size_t capacity = as->equ_capacity ? as->equ_capacity * 2 : 128;
        if (capacity > K3_MAX_EQUS) capacity = K3_MAX_EQUS;
        if (capacity > SIZE_MAX / sizeof(*as->equs)) {
            report(as, line, "constant allocation size overflow"); return;
        }
        equ_t *equs = realloc(as->equs, capacity * sizeof(*equs));
        if (!equs) { report(as, line, "cannot allocate constants"); return; }
        as->equs = equs;
        as->equ_capacity = capacity;
    }
    equ_t *entry = &as->equs[as->nequs++];
    safe_strcpy(entry->name, name, sizeof(entry->name));
    entry->val = val;
}

static int find_equ(const assembler_t *as, const char *name)
{
    for (int i = 0; i < as->nequs; ++i) {
        if (strcmp(as->equs[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static bool parse_register(const char *s, unsigned *out)
{
    const char *p = s;
    char *end = NULL;
    int64_t v;

    if (s == NULL) {
        return false;
    }
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (*p == '[') {
        ++p;
    }
    if (tolower((unsigned char)*p) != 'r') {
        return false;
    }
    ++p;
    if (!isdigit((unsigned char)*p)) {
        return false;
    }
    errno = 0;
    v = strtol(p, &end, 10);
    if (end == p || (*end != '\0' && *end != ']')) {
        return false;
    }
    if (v < 0 || v > 7) {
        return false;
    }
    *out = (unsigned)v;
    return true;
}

static bool parse_char_literal(const char *s, int64_t *out)
{
    if (s == NULL) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '#') s++;
    if (*s != '\'') return false;
    s++;
    if (*s == '\\') {
        s++;
        switch (*s) {
        case 'n': *out = '\n'; break;
        case 't': *out = '\t'; break;
        case 'r': *out = '\r'; break;
        case '0': *out = 0; break;
        case 'e': *out = 27; break;
        case '\\': *out = '\\'; break;
        case '\'': *out = '\''; break;
        case '\"': *out = '\"'; break;
        default: *out = (unsigned char)*s; break;
        }
        s++;
    } else {
        *out = (unsigned char)*s;
        s++;
    }
    return (*s == '\'');
}

static bool parse_ternary_literal(const char *s, int64_t *out)
{
    if (s == NULL) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '#') s++;
    if (strncmp(s, "0t", 2) == 0 || strncmp(s, "0T", 2) == 0) {
        s += 2;
    } else if (*s == 't' || *s == 'T') {
        s += 1;
    } else {
        return false;
    }
    if (*s == '\0') return false;
    int64_t val = 0;
    for (; *s != '\0'; s++) {
        val *= 3;
        if (*s == '+') val += 1;
        else if (*s == '-') val -= 1;
        else if (*s == '0') val += 0;
        else return false;
        if (val < K3_WORD_MIN || val > K3_WORD_MAX) return false;
    }
    *out = val;
    return true;
}

static bool parse_integer(assembler_t *as, const char *s, int64_t *out)
{
    const char *p = s;
    char *end = NULL;
    int64_t v;

    if (s == NULL) {
        return false;
    }
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (*p == '#') {
        ++p;
    }
    if (*p == '\0') {
        return false;
    }

    if (parse_char_literal(s, out)) {
        return true;
    }
    if (parse_ternary_literal(s, out)) {
        return true;
    }

    int eq = find_equ(as, p);
    if (eq >= 0) {
        *out = as->equs[eq].val;
        return true;
    }

    errno = 0;
    if (*p == '@') {
        char *tail; errno = 0;
        unsigned long long address = strtoull(p + 1, &tail, 10);
        if (p[1] == '-' || tail == p + 1 || *tail || errno || address > K3_ADDRESS_MAX) return false;
        return k3_address_to_value(address, out);
    }
    v = strtol(p, &end, 10);
    if (errno == ERANGE || end == p || *end != '\0') {
        return false;
    }
    *out = v;
    return true;
}

static void put_digits(trit_t *t, unsigned value, size_t width)
{
    for (size_t i = 0; i < width; ++i) {
        t[i] = (trit_t)((int)((value / pow3u((unsigned)i)) % 3u) - 1);
    }
}

static void put_register(trit_t *t, int reg)
{
    if (reg < 0) {
        t[0] = 0;
        t[1] = 0;
        return;
    }
    put_digits(t, (unsigned)reg, 2);
}

static bt_word encode(unsigned opcode, int a, int b, int c)
{
    bt_word w;

    bt_word_zero(&w);
    put_digits(&w.t[0], opcode, 4);
    put_register(&w.t[4], a);
    put_register(&w.t[6], b);
    put_register(&w.t[8], c);
    return w;
}

static bool encode_imm(bt_word *w, unsigned opcode, int a, int64_t imm)
{
    bt_word_zero(w);
    put_digits(&w->t[0], opcode, 4);
    put_register(&w->t[4], a);
    return bt_from_i64(imm, &w->t[10], K3_ISA_IMM_TRITS);
}

static bool encode_imm_none(bt_word *w, unsigned opcode, int64_t imm)
{
    bt_word_zero(w);
    put_digits(&w->t[0], opcode, 4);
    return bt_from_i64(imm, &w->t[10], K3_ISA_IMM_TRITS);
}

static bool fits_imm(int64_t v)
{
    return v >= K3_ISA_IMM_MIN && v <= K3_ISA_IMM_MAX;
}

static bool fits_i27(int64_t v)
{
    return v >= K3_WORD_MIN && v <= K3_WORD_MAX;
}

static bool resolve_address(assembler_t *as, int line, const char *name,
                            int64_t literal_pc, int64_t *value)
{
    /* Keep numeric literals distinct from symbol addresses. An ABS27 addend
     * is a signed word displacement, applied to the logical address before
     * encoding, never to its balanced register representation. */
    bool wrapping = strncmp(name, "wrap(", 5) == 0;
    char unwrapped[128];
    if (wrapping) {
        size_t length = strlen(name);
        if (length < 7 || name[length - 1] != ')' || length - 6 >= sizeof(unwrapped)) return false;
        memcpy(unwrapped, name + 5, length - 6);
        unwrapped[length - 6] = '\0'; name = unwrapped;
    } else if (parse_integer(as, name, value)) return true;
    const char *relocation_type = wrapping ? "WRAP27" : "ABS27";
    char symbol[64];
    int64_t addend = 0;
    const char *sign = strpbrk(name, "+-");
    if (sign) {
        size_t length = (size_t)(sign - name);
        if (!length || length >= sizeof(symbol)) return false;
        memcpy(symbol, name, length); symbol[length] = '\0';
        if (!object_symbol_valid(symbol) || !isdigit((unsigned char)sign[1])) return false;
        char *end;
        errno = 0;
        addend = strtoll(sign, &end, 10);
        if (errno || *end || !fits_i27(addend)) return false;
    } else {
        if (strlen(name) >= sizeof(symbol)) return false;
        safe_strcpy(symbol, name, sizeof(symbol));
    }
    int label = find_label(as, symbol);
    if (label >= 0) {
        if (!add_relocation(as, line, literal_pc, relocation_type, symbol, addend)) return false;
        if (g_object_mode) { *value = 0; return true; }
        if (wrapping) {
            int64_t address = (as->labels[label].addr + addend) % (int64_t)K3_ADDRESS_SPACE_WORDS;
            if (address < 0) address += (int64_t)K3_ADDRESS_SPACE_WORDS;
            return k3_address_to_value((k3_addr)address, value);
        }
        k3_addr address;
        return k3_address_add((k3_addr)as->labels[label].addr, addend, &address) &&
               k3_address_to_value(address, value);
    }
    int declaration = find_declaration(as, symbol);
    if (g_object_mode && declaration >= 0 && as->declarations[declaration].external) {
        *value = 0;
        return add_relocation(as, line, literal_pc, relocation_type, symbol, addend);
    }
    return false;
}

static int instruction_size(assembler_t *as, const instr_t *in)
{
    const char *mnem = in->mnem;

    if (strcmp(mnem, "NOP") == 0 || strcmp(mnem, "HALT") == 0 ||
        strcmp(mnem, "MOV") == 0 || strcmp(mnem, "LDI") == 0 ||
        strcmp(mnem, "ADD") == 0 || strcmp(mnem, "ADDI") == 0 ||
        strcmp(mnem, "SUB") == 0 || strcmp(mnem, "SUBI") == 0 ||
        strcmp(mnem, "NEG") == 0 || strcmp(mnem, "MUL") == 0 ||
        strcmp(mnem, "CMP") == 0 || strcmp(mnem, "SHL") == 0 ||
        strcmp(mnem, "SHLI") == 0 || strcmp(mnem, "SHR") == 0 ||
        strcmp(mnem, "SHRI") == 0 || strcmp(mnem, "LOAD") == 0 ||
        strcmp(mnem, "STORE") == 0 || strcmp(mnem, "LDT") == 0 ||
        strcmp(mnem, "STT") == 0 ||
        strcmp(mnem, "BRZ") == 0 || strcmp(mnem, "BRNZ") == 0 ||
        strcmp(mnem, "BRN") == 0 || strcmp(mnem, "BRP") == 0 ||
        strcmp(mnem, "TRAP") == 0 || strcmp(mnem, "CMPI") == 0 ||
        strcmp(mnem, "RET") == 0 || strcmp(mnem, "CLR") == 0 ||
        strcmp(mnem, "INC") == 0 || strcmp(mnem, "DEC") == 0 ||
        strcmp(mnem, "ERET") == 0 || strcmp(mnem, "SETVEC") == 0) {
        return 1;
    }
    if (strcmp(mnem, "JMP") == 0) {
        unsigned reg = 0;
        if (in->nops > 0 && parse_register(in->ops[0], &reg)) {
            return 1;
        }
        return 3; /* LI r5, target; JMP r5 */
    }
    if (strcmp(mnem, "LI") == 0 || strcmp(mnem, "PUSH") == 0 ||
        strcmp(mnem, "POP") == 0) {
        return 2;
    }
    if (strcmp(mnem, "CALL") == 0) {
        unsigned reg = 0;
        if (in->nops > 0 && parse_register(in->ops[0], &reg)) {
            return 3; /* LI r6, pc+3; JMP rA */
        }
        return 5;     /* LI r6, pc+5; LI r5, target; JMP r5 */
    }
    if (strcmp(mnem, ".WORD") == 0) {
        return 1;
    }
    if (strcmp(mnem, ".SPACE") == 0 || strcmp(mnem, ".ZERO") == 0) {
        int64_t count = 0;
        if (in->nops > 0 && parse_integer(as, in->ops[0], &count) && count >= 0 && count <= as->word_limit) {
            return (int)count;
        }
        return 1;
    }
    if (strcmp(mnem, ".STRING") == 0) {
        size_t len = 0;
        (void)decode_quoted_string(in->raw, NULL, 0, &len);
        return (int)len + 1; /* null terminated */
    }
    if (strcmp(mnem, ".ASCII") == 0) {
        size_t len = 0;
        (void)decode_quoted_string(in->raw, NULL, 0, &len);
        return (int)len;
    }
    if (strcmp(mnem, ".EQU") == 0 || strcmp(mnem, ".SET") == 0 ||
        strcmp(mnem, ".INCLUDE") == 0) {
        return 0;
    }
    return -1;
}

static bool need_operands(assembler_t *as, int line,
                          const instr_t *in, int count)
{
    if (in->nops != count) {
        char msg[192];
        snprintf(msg, sizeof(msg),
                 "%s expects %d operand%s, got %d",
                 in->mnem, count, count == 1 ? "" : "s", in->nops);
        report(as, line, msg);
        return false;
    }
    return true;
}

static bool operand_register(assembler_t *as, int line,
                             const instr_t *in, int index, unsigned *out)
{
    if (!parse_register(in->ops[index], out)) {
        char msg[192];
        snprintf(msg, sizeof(msg), "invalid register '%s'",
                 in->ops[index]);
        report(as, line, msg);
        return false;
    }
    return true;
}

static bool operand_imm(assembler_t *as, int line,
                       const instr_t *in, int index, int64_t *out)
{
    if (!parse_integer(as, in->ops[index], out)) {
        char msg[192];
        snprintf(msg, sizeof(msg), "invalid immediate '%s'",
                 in->ops[index]);
        report(as, line, msg);
        return false;
    }
    if (!fits_imm(*out)) {
        char msg[192];
        snprintf(msg, sizeof(msg),
                 "immediate %" PRId64 " does not fit in 17 trits (-64570081..64570081)", *out);
        report(as, line, msg);
        return false;
    }
    return true;
}

static bool operand_branch(assembler_t *as, int line,
                           const instr_t *in, int index, int64_t pc, int64_t *out)
{
    int64_t value;

    if (parse_integer(as, in->ops[index], &value)) {
        *out = value;
    } else {
        int id = find_label(as, in->ops[index]);
        int declaration = find_declaration(as, in->ops[index]);
        /* A local definition can be preempted by the final strong binding. */
        if (id < 0 || (declaration >= 0 && as->declarations[declaration].weak)) {
            if (g_object_mode && declaration >= 0 && as->declarations[declaration].external) {
                *out = 0;
                return add_relocation(as, line, pc, "REL17", in->ops[index], 0);
            }
            char msg[192];
            snprintf(msg, sizeof(msg), "unknown label '%s'",
                     in->ops[index]);
            report(as, line, msg);
            return false;
        }
        /* Text sets move independently at link time. A crossing needs one final displacement. */
        for(int i=0;g_object_mode && i<as->nsections;i++) {
            int64_t boundary=as->section_offsets[i];
            /* Private C bodies can be placed independently. Preserve every
             * inter-function edge even within the same input section. */
            if((pc<boundary)!=(as->labels[id].addr<boundary) ||
               (!strcmp(as->section_names[i],".k3.private") &&
                pc>=boundary && !strncmp(in->ops[index],"fn_",3))) {
                *out=0;
                return add_relocation(as,line,pc,"REL17",in->ops[index],0);
            }
        }
        *out = as->labels[id].addr - (pc + 1);
    }
    if (!fits_imm(*out)) {
        char msg[160];
        snprintf(msg, sizeof(msg),
                 "branch offset %" PRId64 " does not fit in 17 trits (-64570081..64570081); "
                 "use a longer jump sequence", *out);
        report(as, line, msg);
        return false;
    }
    return true;
}

static void format_trits_list(const bt_word *w, char out[K3_TRITS + 1])
{
    for (size_t i = 0; i < K3_TRITS; ++i) {
        out[i] = w->t[i] < 0 ? '-' : (w->t[i] > 0 ? '+' : '0');
    }
    out[K3_TRITS] = '\0';
}

static void emit(assembler_t *as, int line, int64_t addr, const bt_word *w)
{
    if (as->nwords >= as->word_limit) {
        report(as, line, "program too large");
        return;
    }
    if (g_list_file != NULL) {
        char trits[K3_TRITS + 1];
        int64_t value = 0;
        (void)bt_word_to_i64(w, &value);
        format_trits_list(w, trits);
        fprintf(g_list_file, "%04" PRId64 ": %14lld  t=[%s]\n", addr, (long long)value,
                trits);
    }
    as->words[as->nwords++] = *w;
}

static void assemble_instruction(assembler_t *as, int line,
                                 instr_t *in, int64_t pc)
{
    unsigned a = 0;
    unsigned b = 0;
    unsigned c = 0;
    int64_t imm = 0;
    bt_word w;

    if (strcmp(in->mnem, "NOP") == 0) {
        if (!need_operands(as, line, in, 0)) return;
        w = encode(K3_OP_NOP, -1, -1, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "HALT") == 0) {
        if (!need_operands(as, line, in, 0)) return;
        w = encode(K3_OP_HALT, -1, -1, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "MOV") == 0) {
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_register(as, line, in, 1, &b)) return;
        w = encode(K3_OP_MOV, (int)a, (int)b, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "LDI") == 0) {
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_imm(as, line, in, 1, &imm)) return;
        if (!encode_imm(&w, K3_OP_LDI, (int)a, imm)) {
            report(as, line, "immediate out of range");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "ADD") == 0 || strcmp(in->mnem, "SUB") == 0 ||
               strcmp(in->mnem, "MUL") == 0 || strcmp(in->mnem, "CMP") == 0 ||
               strcmp(in->mnem, "SHL") == 0 || strcmp(in->mnem, "SHR") == 0) {
        unsigned opcode;
        if (strcmp(in->mnem, "ADD") == 0) opcode = K3_OP_ADD;
        else if (strcmp(in->mnem, "SUB") == 0) opcode = K3_OP_SUB;
        else if (strcmp(in->mnem, "MUL") == 0) opcode = K3_OP_MUL;
        else if (strcmp(in->mnem, "CMP") == 0) opcode = K3_OP_CMP;
        else if (strcmp(in->mnem, "SHL") == 0) opcode = K3_OP_SHL;
        else opcode = K3_OP_SHR;
        if (!need_operands(as, line, in, 3)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_register(as, line, in, 1, &b)) return;
        if (!operand_register(as, line, in, 2, &c)) return;
        w = encode(opcode, (int)a, (int)b, (int)c);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "ADDI") == 0 || strcmp(in->mnem, "SUBI") == 0 ||
               strcmp(in->mnem, "CMPI") == 0) {
        unsigned opcode;
        if (strcmp(in->mnem, "ADDI") == 0) opcode = K3_OP_ADDI;
        else if (strcmp(in->mnem, "SUBI") == 0) opcode = K3_OP_SUBI;
        else opcode = K3_OP_CMPI;
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_imm(as, line, in, 1, &imm)) return;
        if (!encode_imm(&w, opcode, (int)a, imm)) {
            report(as, line, "immediate out of range");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "SHLI") == 0 || strcmp(in->mnem, "SHRI") == 0) {
        unsigned opcode = strcmp(in->mnem, "SHLI") == 0 ? K3_OP_SHLI : K3_OP_SHRI;
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_imm(as, line, in, 1, &imm)) return;
        if (imm < 0 || imm > K3_TRITS - 1) {
            char msg[192];
            snprintf(msg, sizeof(msg), "shift amount %" PRId64 " must be 0..%d", imm, K3_TRITS - 1);
            report(as, line, msg);
            return;
        }
        if (!encode_imm(&w, opcode, (int)a, imm)) {
            report(as, line, "immediate out of range");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "NEG") == 0) {
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_register(as, line, in, 1, &b)) return;
        w = encode(K3_OP_NEG, (int)a, (int)b, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "LOAD") == 0 || strcmp(in->mnem, "STORE") == 0 ||
               strcmp(in->mnem, "LDT") == 0 || strcmp(in->mnem, "STT") == 0) {
        unsigned opcode;
        if (strcmp(in->mnem, "LOAD") == 0) opcode = K3_OP_LOAD;
        else if (strcmp(in->mnem, "STORE") == 0) opcode = K3_OP_STORE;
        else if (strcmp(in->mnem, "LDT") == 0) opcode = K3_OP_LDT;
        else opcode = K3_OP_STT;
        bool tryte_op = opcode == K3_OP_LDT || opcode == K3_OP_STT;
        if (!need_operands(as, line, in, tryte_op && in->nops == 3 ? 3 : 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_register(as, line, in, 1, &b)) return;
        w = encode(opcode, (int)a, (int)b, -1);
        if (tryte_op && in->nops == 3) {
            int64_t slot;
            if (!parse_integer(as, in->ops[2], &slot) || slot < 0 || slot > 2) {
                report(as, line, "tryte slot must be 0..2"); return;
            }
            (void)bt_from_i64(slot + 1, &w.t[10], K3_ISA_IMM_TRITS);
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "JMP") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        if (parse_register(in->ops[0], &a)) {
            w = encode(K3_OP_JMP, (int)a, -1, -1);
            emit(as, line, pc, &w);
        } else {
            if (!resolve_address(as, line, in->ops[0], pc + 1, &imm)) {
                char msg[192];
                snprintf(msg, sizeof(msg), "unknown jmp target '%s'", in->ops[0]);
                report(as, line, msg);
                return;
            }
            w = encode(K3_OP_LI, 5, -1, -1);
            emit(as, line, pc, &w);
            bt_word_zero(&w);
            (void)bt_word_from_i64(imm, &w);
            emit(as, line, pc + 1, &w);
            w = encode(K3_OP_JMP, 5, -1, -1);
            emit(as, line, pc + 2, &w);
        }
    } else if (strcmp(in->mnem, "BRZ") == 0 || strcmp(in->mnem, "BRNZ") == 0 ||
               strcmp(in->mnem, "BRN") == 0 || strcmp(in->mnem, "BRP") == 0) {
        unsigned opcode;
        if (strcmp(in->mnem, "BRZ") == 0) opcode = K3_OP_BRZ;
        else if (strcmp(in->mnem, "BRNZ") == 0) opcode = K3_OP_BRNZ;
        else if (strcmp(in->mnem, "BRN") == 0) opcode = K3_OP_BRN;
        else opcode = K3_OP_BRP;
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!operand_branch(as, line, in, 1, pc, &imm)) return;
        if (!encode_imm(&w, opcode, (int)a, imm)) {
            report(as, line, "immediate out of range");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "TRAP") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        if (!parse_integer(as, in->ops[0], &imm)) {
            char msg[192];
            snprintf(msg, sizeof(msg), "invalid trap code '%s'", in->ops[0]);
            report(as, line, msg);
            return;
        }
        if (!fits_imm(imm)) {
            report(as, line, "trap code does not fit in 17 trits (-64570081..64570081)");
            return;
        }
        if (!encode_imm_none(&w, K3_OP_TRAP, imm)) {
            report(as, line, "immediate out of range");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "LI") == 0) {
        if (!need_operands(as, line, in, 2)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        if (!resolve_address(as, line, in->ops[1], pc + 1, &imm)) {
            char msg[192];
            snprintf(msg, sizeof(msg), "invalid literal '%s'", in->ops[1]);
            report(as, line, msg);
            return;
        }
        if (!fits_i27(imm)) {
            char msg[192];
            snprintf(msg, sizeof(msg),
                     "literal %" PRId64 " does not fit in 27 trits (-3812798742493..3812798742493)", imm);
            report(as, line, msg);
            return;
        }
        w = encode(K3_OP_LI, (int)a, -1, -1);
        emit(as, line, pc, &w);
        bt_word_zero(&w);
        if (!bt_word_from_i64((int64_t)imm, &w)) {
            report(as, line, "internal: literal encoding failed");
            return;
        }
        if (g_list_file != NULL) {
            char trits[K3_TRITS + 1];
            int64_t value = 0;
            (void)bt_word_to_i64(&w, &value);
            format_trits_list(&w, trits);
            fprintf(g_list_file, "%04" PRId64 ": %14lld  t=[%s]  (literal)\n",
                    as->nwords, (long long)value, trits);
        }
        if (as->nwords >= as->word_limit) {
            report(as, line, "program too large");
            return;
        }
        as->words[as->nwords++] = w;
    } else if (strcmp(in->mnem, ".WORD") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        if (!parse_integer(as, in->ops[0], &imm)) {
            if (!resolve_address(as, line, in->ops[0], pc, &imm)) {
                char msg[192];
                snprintf(msg, sizeof(msg), "invalid word '%s'", in->ops[0]);
                report(as, line, msg);
                return;
            }
        }
        if (!fits_i27(imm)) {
            report(as, line, "word does not fit in 27 trits (-3812798742493..3812798742493)");
            return;
        }
        bt_word_zero(&w);
        if (!bt_word_from_i64((int64_t)imm, &w)) {
            report(as, line, "internal: word encoding failed");
            return;
        }
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, ".SPACE") == 0 || strcmp(in->mnem, ".ZERO") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        if (!parse_integer(as, in->ops[0], &imm) || imm < 0 || imm > as->word_limit) {
            report(as, line, "invalid space count");
            return;
        }
        bt_word_zero(&w);
        for (int64_t i = 0; i < imm; ++i) {
            emit(as, line, pc + i, &w);
        }
    } else if (strcmp(in->mnem, ".STRING") == 0 || strcmp(in->mnem, ".ASCII") == 0) {
        char str_buf[1024];
        size_t len = 0;
        if (!decode_quoted_string(in->raw, str_buf, sizeof(str_buf), &len)) {
            report(as, line, "malformed string literal");
            return;
        }
        for (size_t i = 0; i < len; ++i) {
            bt_word_zero(&w);
            (void)bt_word_from_i64((int64_t)(unsigned char)str_buf[i], &w);
            emit(as, line, pc + (int64_t)i, &w);
        }
        if (strcmp(in->mnem, ".STRING") == 0) {
            bt_word_zero(&w);
            emit(as, line, pc + (int64_t)len, &w);
        }
    } else if (strcmp(in->mnem, "PUSH") == 0) {
        /* ADDI r7, #-1 ; STORE rx, [r7] */
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        encode_imm(&w, K3_OP_ADDI, 7, -1);
        emit(as, line, pc, &w);
        w = encode(K3_OP_STORE, (int)a, 7, -1);
        emit(as, line, pc + 1, &w);
    } else if (strcmp(in->mnem, "POP") == 0) {
        /* LOAD rx, [r7] ; ADDI r7, #1 */
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        w = encode(K3_OP_LOAD, (int)a, 7, -1);
        emit(as, line, pc, &w);
        encode_imm(&w, K3_OP_ADDI, 7, 1);
        emit(as, line, pc + 1, &w);
    } else if (strcmp(in->mnem, "CLR") == 0) {
        /* LDI rx, #0 */
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        encode_imm(&w, K3_OP_LDI, (int)a, 0);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "INC") == 0) {
        /* ADDI rx, #1 */
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        encode_imm(&w, K3_OP_ADDI, (int)a, 1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "DEC") == 0) {
        /* ADDI rx, #-1 */
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        encode_imm(&w, K3_OP_ADDI, (int)a, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "RET") == 0) {
        /* JMP r6 */
        if (!need_operands(as, line, in, 0)) return;
        w = encode(K3_OP_JMP, 6, -1, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "ERET") == 0) {
        if (!need_operands(as, line, in, 0)) return;
        w = encode(K3_OP_ERET, -1, -1, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "SETVEC") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        if (!operand_register(as, line, in, 0, &a)) return;
        w = encode(K3_OP_SETVEC, (int)a, -1, -1);
        emit(as, line, pc, &w);
    } else if (strcmp(in->mnem, "CALL") == 0) {
        if (!need_operands(as, line, in, 1)) return;
        unsigned call_reg;
        int words = parse_register(in->ops[0], &call_reg) ? 3 : 5;
        if (!k3_address_range((k3_addr)pc, (uint64_t)words + 1)) {
            report(as, line, "CALL return address exceeds logical namespace"); return;
        }
        if (parse_register(in->ops[0], &a)) {
            if (!add_relocation(as, line, pc + 1, "BASE27", "", pc + 3)) return;
            /* LI r6, pc + 3 ; JMP rA */
            w = encode(K3_OP_LI, 6, -1, -1);
            emit(as, line, pc, &w);
            bt_word_zero(&w);
            (void)bt_word_from_i64(pc + 3 <= K3_WORD_MAX ? pc + 3 : pc + 3 - (int64_t)K3_ADDRESS_SPACE_WORDS, &w);
            emit(as, line, pc + 1, &w);
            w = encode(K3_OP_JMP, (int)a, -1, -1);
            emit(as, line, pc + 2, &w);
        } else {
            /* LI r6, pc + 5 ; LI r5, target ; JMP r5 */
            if (!add_relocation(as, line, pc + 1, "BASE27", "", pc + 5)) return;
            if (!resolve_address(as, line, in->ops[0], pc + 3, &imm)) {
                char msg[192];
                snprintf(msg, sizeof(msg), "unknown call target '%s'", in->ops[0]);
                report(as, line, msg);
                return;
            }
            w = encode(K3_OP_LI, 6, -1, -1);
            emit(as, line, pc, &w);
            bt_word_zero(&w);
            (void)bt_word_from_i64(pc + 5 <= K3_WORD_MAX ? pc + 5 : pc + 5 - (int64_t)K3_ADDRESS_SPACE_WORDS, &w);
            emit(as, line, pc + 1, &w);

            w = encode(K3_OP_LI, 5, -1, -1);
            emit(as, line, pc + 2, &w);
            bt_word_zero(&w);
            (void)bt_word_from_i64(imm, &w);
            emit(as, line, pc + 3, &w);

            w = encode(K3_OP_JMP, 5, -1, -1);
            emit(as, line, pc + 4, &w);
        }
    } else if (strcmp(in->mnem, ".EQU") == 0 || strcmp(in->mnem, ".SET") == 0) {
        /* Handled in pass loop */
    } else {
        char msg[192];
        snprintf(msg, sizeof(msg), "unknown mnemonic '%s'", in->mnem);
        report(as, line, msg);
    }
}

static bool run_pass(assembler_t *as, const char *filepath, int pass, int64_t *pc_out, int depth);

static void define_label(assembler_t *as, int lineno, const char *name, int64_t pc)
{
    if (g_object_mode && !object_symbol_valid(name)) {
        report(as, lineno, "invalid object symbol");
        return;
    }
    if (find_label(as, name) >= 0) {
        char msg[96];
        snprintf(msg, sizeof(msg), "duplicate label '%.63s'", name);
        report(as, lineno, msg);
        return;
    }
    if (as->nlabels >= K3_MAX_LABELS) {
        report(as, lineno, "too many labels");
        return;
    }
    if ((size_t)as->nlabels == as->label_capacity) {
        size_t capacity = as->label_capacity ? as->label_capacity * 2 : 128;
        if (capacity > K3_MAX_LABELS) capacity = K3_MAX_LABELS;
        if (capacity > SIZE_MAX / sizeof(*as->labels)) {
            report(as, lineno, "label allocation size overflow");
            return;
        }
        label_t *labels = realloc(as->labels, capacity * sizeof(*labels));
        if (!labels) {
            report(as, lineno, "cannot allocate labels");
            return;
        }
        as->labels = labels;
        as->label_capacity = capacity;
    }
    safe_strcpy(as->labels[as->nlabels].name, name, sizeof(as->labels[0].name));
    as->labels[as->nlabels].addr = pc;
    as->nlabels++;
}

static bool run_pass_file(assembler_t *as, FILE *f, const char *filepath, int pass, int64_t *pc_out, int depth)
{
    char line[1024];
    int64_t pc = *pc_out;
    int lineno = 0;

    while (fgets(line, sizeof(line), f) != NULL) {
        char buf[1024];
        char *rest;
        char name[64];
        instr_t in;

        lineno++;
        if (strlen(line) == sizeof(line) - 1 && line[sizeof(line) - 2] != '\n') {
            int next = fgetc(f);
            if (next != EOF && next != '\n') {
                while (next != EOF && next != '\n') next = fgetc(f);
                report(as, lineno, "source line exceeds 1023 bytes");
                continue;
            }
        }

        memcpy(buf, line, strlen(line) + 1);
        strip_comment(buf);
        trim(buf);

        rest = buf;
        while (take_label(rest, name, sizeof(name), &rest)) {
            if (pass == 1) {
                define_label(as, lineno, name, pc);
            }
        }

        trim(rest);
        if (rest[0] == '\0') {
            continue;
        }

        tokenize(rest, &in);
        if (in.invalid) {
            report(as, lineno, "malformed or oversized operand");
            continue;
        }
        if (in.mnem[0] == '\0') {
            continue;
        }

        if (strcmp(in.mnem, ".WEAK") == 0) {
            if (!g_object_mode) report(as,lineno,"weak binding requires object output");
            else if (need_operands(as,lineno,&in,1) && pass==1 &&
                     add_declaration(as,lineno,in.ops[0],false))
                as->declarations[find_declaration(as,in.ops[0])].weak=true;
            continue;
        }
        if (strcmp(in.mnem, ".GLOBAL") == 0 || strcmp(in.mnem, ".EXTERN") == 0) {
            if (need_operands(as, lineno, &in, 1) && pass == 1)
                (void)add_declaration(as, lineno, in.ops[0], strcmp(in.mnem, ".GLOBAL") == 0);
            continue;
        }

        if (strcmp(in.mnem, ".SECTION") == 0) {
            if (!need_operands(as, lineno, &in, 1)) continue;
            const char *name=in.ops[0];
            if (strcmp(name,".text") && strcmp(name,".rodata") && strcmp(name,".data") && strcmp(name,".bss") &&
                strcmp(name,".head.text") && strcmp(name,".ref.data") &&
                strcmp(name,".ref.text") && strcmp(name,".init.text") && strcmp(name,".init.data") && strcmp(name,".data..once") &&
                !k3_initcall_index(name) && !k3_class_index(name) && strcmp(name,".data..init_thread_info") &&
                strcmp(name,".init.rodata") && strcmp(name,".init.setup") &&
                strcmp(name,"__ex_table") && strcmp(name,"__param") && strcmp(name,".modinfo") && strcmp(name,".k3.private") && strcmp(name,".k3.literals") && strcmp(name,".k3.uword") &&
                strcmp(name,".k3.arith") && strcmp(name,".k3.linux.notes") && strcmp(name,".softirqentry.text") && strcmp(name,".cpuidle.text") && strcmp(name,".sched.text") &&
                strcmp(name,".noinstr.text")) {
                report(as,lineno,"unsupported native section");continue;
            }
            /* Pass two needs the full section map for forward branches. */
            if (pass==1) {
                if(as->nsections && strcmp(name,as->section_names[as->nsections-1])==0) continue;
                bool duplicate=false;
                for(int i=0;i<as->nsections;i++) if(strcmp(name,as->section_names[i])==0) duplicate=true;
                if(duplicate || as->nsections==K3_SECTION_LIMIT || (!as->nsections && pc!=(int64_t)g_load_base)) {
                    report(as,lineno,"sections must be contiguous, unique and cover the whole object");continue;
                }
                safe_strcpy(as->section_names[as->nsections],name,sizeof(as->section_names[0]));
                as->section_offsets[as->nsections++]=pc-(int64_t)g_load_base;
            }
            continue;
        }

        /* Check for .EQU / .SET */
        if (strcmp(in.mnem, ".EQU") == 0 || strcmp(in.mnem, ".SET") == 0) {
            if (in.nops == 2) {
                int64_t val = 0;
                bool numeric = parse_integer(as, in.ops[1], &val);
                /* A section-relative alias inherits the label offset, not
                 * its binding. Only already defined targets are supported. */
                if (g_object_mode && !strcmp(in.mnem, ".SET") &&
                    !numeric && object_symbol_valid(in.ops[1])) {
                    if (pass == 1) {
                        int target = find_label(as, in.ops[1]);
                        if (target < 0 || find_equ(as, in.ops[0]) >= 0)
                            report(as, lineno, "invalid or undefined .set alias");
                        else
                            define_label(as, lineno, in.ops[0], as->labels[target].addr);
                    }
                    continue;
                }
                if (numeric) {
                    if (pass == 1 && find_equ(as, in.ops[0]) < 0)
                        add_equ(as, lineno, in.ops[0], val);
                } else {
                    report(as, lineno, "invalid equ value");
                }
            } else {
                report(as, lineno, ".equ expects 2 operands (NAME, VALUE)");
            }
            continue;
        }

        /* Check for .INCLUDE */
        if (strcmp(in.mnem, ".INCLUDE") == 0) {
            if (in.nops == 1) {
                if (depth >= K3_MAX_INCLUDE_DEPTH) {
                    report(as, lineno, "include depth limit exceeded");
                    continue;
                }
                /* Absolute paths stand alone; relative paths belong to the
                 * including file, including nested includes. Never truncate. */
                const char *slash = strrchr(filepath, '/');
                size_t dirlen = in.include_path[0] != '/' && slash ? (size_t)(slash - filepath + 1) : 0;
                size_t pathlen = strlen(in.include_path);
                if (dirlen > SIZE_MAX - pathlen - 1) {
                    report(as, lineno, "include path exceeds host size");
                    continue;
                }
                char *inc_path = malloc(dirlen + pathlen + 1);
                if (!inc_path) {
                    report(as, lineno, "cannot allocate include path");
                    continue;
                }
                memcpy(inc_path, filepath, dirlen);
                memcpy(inc_path + dirlen, in.include_path, pathlen + 1);
                run_pass(as, inc_path, pass, &pc, depth + 1);
                free(inc_path);
            } else {
                report(as, lineno, ".include expects a quoted path");
            }
            continue;
        }

        /* Explicit word alignment for code/data layout. Padding is zero data,
         * not executable NOPs, and is bounded by the actual image capacity. */
        if (strcmp(in.mnem, ".ALIGN") == 0) {
            int64_t alignment;
            if (!need_operands(as, lineno, &in, 1) ||
                !parse_integer(as, in.ops[0], &alignment) || alignment <= 0 ||
                (uint64_t)alignment > K3_ADDRESS_SPACE_WORDS) {
                report(as, lineno, "invalid word alignment");
                continue;
            }
            if (g_object_mode) {
                uint64_t factor = (uint64_t)alignment;
                while (factor > 1 && factor % 3 == 0) factor /= 3;
                if (factor != 1) { report(as, lineno, "object alignment must be a power of three"); continue; }
                if ((uint64_t)alignment > as->alignment) as->alignment = (uint64_t)alignment;
            }
            uint64_t padding = ((uint64_t)alignment - (uint64_t)pc % (uint64_t)alignment) % (uint64_t)alignment;
            k3_addr next;
            if (!k3_address_add((k3_addr)pc, (int64_t)padding, &next) ||
                (uint64_t)(pc - (int64_t)g_load_base) + padding > (uint64_t)as->word_limit) {
                report(as, lineno, "alignment exceeds address range or image capacity");
                continue;
            }
            if (pass == 2) {
                bt_word zero;
                bt_word_zero(&zero);
                for (uint64_t i = 0; i < padding; ++i) emit(as, lineno, pc + (int64_t)i, &zero);
            }
            pc = (int64_t)next;
            continue;
        }

        int size = instruction_size(as, &in);
        if (size < 0) {
            if (pass == 1) {
                char msg[192];
                snprintf(msg, sizeof(msg), "unknown mnemonic '%s'", in.mnem);
                report(as, lineno, msg);
            }
            continue;
        }

        if (!k3_address_range((k3_addr)pc, (uint64_t)size) ||
            (uint64_t)(pc - (int64_t)g_load_base) + (uint64_t)size > (uint64_t)as->word_limit) {
            report(as, lineno, "image exceeds address range or assembler output capacity");
            continue;
        }
        if (pass == 2) {
            if (g_list_file != NULL && as->errors == 0 && in.mnem[0] != '\0') {
                fprintf(g_list_file, "%04" PRId64 ":            %s\n", pc, in.raw);
            }
            assemble_instruction(as, lineno, &in, pc);
        }
        pc += size;
    }

    if (ferror(f)) {
        fprintf(stderr, "%s: read error\n", filepath);
        as->errors++;
        return false;
    }
    *pc_out = pc;
    return true;
}

static bool run_pass(assembler_t *as, const char *filepath, int pass, int64_t *pc_out, int depth)
{
    FILE *f = fopen(filepath, "r");
    if (f == NULL) {
        fprintf(stderr, "%s: cannot open file\n", filepath);
        as->errors++;
        return false;
    }
    const char *old_path = as->path;
    as->path = filepath;
    bool ok = run_pass_file(as, f, filepath, pass, pc_out, depth);
    as->path = old_path;
    fclose(f);
    return ok;
}

static bool write_object(const char *path, const assembler_t *as)
{
    for(size_t i=0;i<as->ndeclarations;i++) {
        if(as->declarations[i].weak && !as->nsections) {
            fprintf(stderr,"weak binding requires sectioned output\n");
            return false;
        }
    }
    for(int section=0;section<as->nsections;section++) if(strcmp(as->section_names[section],".bss")==0) {
        int64_t start=as->section_offsets[section],end=section+1<as->nsections ? as->section_offsets[section+1] : as->nwords;
        for(int64_t i=start;i<end;i++) if(bt_word_value(&as->words[i])!=0) {
            fprintf(stderr,"nonzero word in native .bss\n");return false;
        }
        for(size_t i=0;i<as->nrelocations;i++) if(as->relocations[i].offset>=(uint64_t)start && as->relocations[i].offset<(uint64_t)end) {
            fprintf(stderr,"relocation in native .bss\n");return false;
        }
    }
    FILE *out = fopen(path, "w");
    if (!out) { fprintf(stderr, "%s: cannot write object\n", path); return false; }
    fprintf(out, "{\"format\":\"K3O\",\"version\":%d,\"word_trits\":27,\"alignment\":%" PRIu64 ",\"words\":[", as->nsections ? 2 : 1, as->alignment);
    for (int64_t i = 0; i < as->nwords; ++i)
        fprintf(out, "%s%" PRId64, i ? "," : "", bt_word_value(&as->words[i]));
    fputs("],\"symbols\":[", out);
    for (int i = 0; i < as->nlabels; ++i) {
        int declaration = find_declaration(as, as->labels[i].name);
        bool exported = declaration >= 0 && (as->declarations[declaration].exported ||
                                             as->declarations[declaration].weak);
        fprintf(out, "%s{\"name\":\"%s\",\"offset\":%" PRId64 ",\"global\":%s}",
                i ? "," : "", as->labels[i].name, as->labels[i].addr, exported ? "true" : "false");
    }
    fputs("],\"relocations\":[", out);
    for (size_t i = 0; i < as->nrelocations; ++i) {
        const relocation_t *r = &as->relocations[i];
        fprintf(out, "%s{\"offset\":%" PRIu64 ",\"type\":\"%s\",\"symbol\":\"%s\",\"addend\":%" PRId64 "}",
                i ? "," : "", r->offset, r->type, r->symbol, r->addend);
    }
    fputs("]",out);
    bool first_weak=true;
    for(size_t i=0;i<as->ndeclarations;i++) {
        const declaration_t *d=&as->declarations[i];
        if(!d->weak) continue;
        bool needed=find_label(as,d->name)>=0;
        for(size_t j=0;!needed && j<as->nrelocations;j++)
            needed=!strcmp(as->relocations[j].symbol,d->name);
        if(!needed) continue;
        fprintf(out,"%s\"%s\"",first_weak ? ",\"weak\":[" : ",",d->name);
        first_weak=false;
    }
    if(!first_weak) fputc(']',out);
    if(as->nsections) {
        fputs(",\"sections\":[",out);
        for(int i=0;i<as->nsections;i++) {
            int64_t end=i+1<as->nsections ? as->section_offsets[i+1] : as->nwords;
            fprintf(out,"%s{\"name\":\"%s\",\"offset\":%" PRId64 ",\"size\":%" PRId64 "}",i ? "," : "",as->section_names[i],as->section_offsets[i],end-as->section_offsets[i]);
        }
        fputs("]",out);
    }
    fputs("}\n", out);
    bool ok = !ferror(out);
    if (fclose(out) != 0) ok = false;
    if (!ok) fprintf(stderr, "%s: object write failed\n", path);
    return ok;
}

static void add_predefined_equ(assembler_t *as, const char *name, int64_t val)
{
    add_equ(as, 0, name, val);
}

static void init_assembler(assembler_t *as, const char *path)
{
    memset(as, 0, sizeof(*as));
    as->path = path;

    add_predefined_equ(as, "SYS_EXIT", 0);
    add_predefined_equ(as, "SYS_PUTC", 1);
    add_predefined_equ(as, "SYS_GETC", 2);
    add_predefined_equ(as, "SYS_PUTNUM", 3);
    add_predefined_equ(as, "SYS_PUTS", 4);
    add_predefined_equ(as, "SYS_GETNUM", 5);
    add_predefined_equ(as, "SYS_PUTTRITS", 6);
    add_predefined_equ(as, "SYS_GETS", 7);
    add_predefined_equ(as, "SYS_WRITE", 8);
    add_predefined_equ(as, "SYS_RANDOM", 9);
    add_predefined_equ(as, "SYS_RANDOM_TRIT", 10);
    add_predefined_equ(as, "SYS_OPEN", 11);
    add_predefined_equ(as, "SYS_CLOSE", 12);
    add_predefined_equ(as, "SYS_READ", 13);
    add_predefined_equ(as, "SYS_WRITE_FD", 14);
    add_predefined_equ(as, "SYS_SEEK", 15);
    add_predefined_equ(as, "SYS_REMOVE", 16);
    add_predefined_equ(as, "SYS_TIME", 17);
    add_predefined_equ(as, "SYS_SLEEP", 18);
    add_predefined_equ(as, "SYS_CLEAR", 19);
    add_predefined_equ(as, "SYS_SETCURSOR", 20);
    add_predefined_equ(as, "SYS_KEYHIT", 21);
    add_predefined_equ(as, "SYS_MEMSIZE", 22);
    add_predefined_equ(as, "SYS_INSN_COUNT", 23);
    add_predefined_equ(as, "SYS_PUTC_ERR", 24);
    add_predefined_equ(as, "SYS_PUTS_ERR", 25);
    add_predefined_equ(as, "SYS_EXEC", 26);
    add_predefined_equ(as, "SYS_PUTTRITS_COLOR", 27);
    add_predefined_equ(as, "SYS_HOST_INFO", 28);
    add_predefined_equ(as, "SYS_DATETIME", 29);
    add_predefined_equ(as, "SYS_HOST_METRICS", 30);
    add_predefined_equ(as, "SYS_SYSINFO", 31);
    add_predefined_equ(as, "SYS_HELP", 32);
    add_predefined_equ(as, "SYS_DRAW_VRAM", 33);
    add_predefined_equ(as, "SYS_GUI_DESKTOP", 34);
    add_predefined_equ(as, "SYS_RAW_MODE", 35);
    add_predefined_equ(as, "SYS_RENAME", 36);
    add_predefined_equ(as, "SYS_FILE_SIZE", 37);
    add_predefined_equ(as, "SYS_FILE_EXISTS", 38);
    add_predefined_equ(as, "SYS_BANK_SWITCH", 39);

    /* Hardware MMIO Peripheral Architecture (base 6000) */
    add_predefined_equ(as, "IO_UART_DATA", 6000);
    add_predefined_equ(as, "IO_UART_STAT", 6001);
    add_predefined_equ(as, "IO_UART_CTRL", 6002);
    add_predefined_equ(as, "IO_TIMER_L", 6004);
    add_predefined_equ(as, "IO_TIMER_H", 6005);
    add_predefined_equ(as, "IO_TIMER_INT", 6006);
    add_predefined_equ(as, "IO_TIMER_CTRL", 6007);
    add_predefined_equ(as, "IO_RNG_WORD", 6008);
    add_predefined_equ(as, "IO_RNG_TRIT", 6009);
    add_predefined_equ(as, "IO_SYS_RESET", 6010);
    add_predefined_equ(as, "IO_SYS_HALT", 6011);
    add_predefined_equ(as, "IO_SYS_LEDS", 6012);
    add_predefined_equ(as, "IO_SYS_TICKS_L", 6013);
    add_predefined_equ(as, "IO_SYS_TICKS_H", 6014);
    add_predefined_equ(as, "IO_SYS_MEMSIZE", 6015);
    add_predefined_equ(as, "IO_SYS_IRQ_CTRL", 6016);
    add_predefined_equ(as, "IO_SYS_USER_BASE", 6017);
    add_predefined_equ(as, "IO_SYS_USER_LIMIT", 6018);

    /* Hardware Block Storage / Disk Controller */
    add_predefined_equ(as, "IO_DISK_SECTOR", 6020);
    add_predefined_equ(as, "IO_DISK_DMA_ADDR", 6021);
    add_predefined_equ(as, "IO_DISK_COUNT", 6022);
    add_predefined_equ(as, "IO_DISK_CMD", 6023);
    add_predefined_equ(as, "IO_DISK_STATUS", 6024);
    add_predefined_equ(as, "IO_DISK_CAPACITY", 6025);
    add_predefined_equ(as, "DISK_CMD_READ", 1);
    add_predefined_equ(as, "DISK_CMD_WRITE", 2);
    add_predefined_equ(as, "DISK_CMD_SYNC", 3);

    /* Hardware Text Framebuffer / Video RAM Display Controller */
    add_predefined_equ(as, "IO_VRAM_CTRL", 6026);
    add_predefined_equ(as, "IO_VRAM_COLS", 6027);
    add_predefined_equ(as, "IO_VRAM_ROWS", 6028);
    add_predefined_equ(as, "IO_VRAM_BASE", 6030);
    add_predefined_equ(as, "IO_VRAM_SIZE", 100);
    add_predefined_equ(as, "IO_VRAM_END", 6129);
}

int main(int argc, char **argv)
{
    if(argc==2 && strcmp(argv[1],"--version")==0) {
        puts("K3 assembler 0.1.0");return 0;
    }
    const char *input = NULL;
    const char *output = NULL;
    const char *listing = NULL;
    bool binary_mode = false;
    bool large_image = false;
    static assembler_t as;
    int64_t pc = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "usage: %s [-r] [--base ADDRESS] [--entry ADDRESS] [-b] [--large-image] [-o out.k3|out.k3b] [-l listing.lst] in.s\n",
                        argv[0]);
                return 1;
            }
            output = argv[++i];
        } else if (strcmp(argv[i], "--base") == 0 || strcmp(argv[i], "--entry") == 0) {
            bool entry_option = strcmp(argv[i], "--entry") == 0;
            if (i + 1 >= argc) return 1;
            char *end; errno = 0;
            const char *arg = argv[++i];
            uint64_t value = strtoull(arg, &end, 10);
            if (*arg == '-' || end == arg || *end || errno || value > K3_ADDRESS_MAX) return 1;
            if (entry_option) { g_entry = value; g_entry_set = true; }
            else g_load_base = value;
        } else if (strcmp(argv[i], "--large-image") == 0) {
            large_image = true;
        } else if (strcmp(argv[i], "-b") == 0 || strcmp(argv[i], "--binary") == 0) {
            binary_mode = true;
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--relocatable") == 0) {
            g_object_mode = true;
        } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--list") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr,
                        "usage: %s [-r] [--base ADDRESS] [--entry ADDRESS] [-b] [--large-image] [-o out.k3|out.k3b] [-l listing.lst] in.s\n",
                        argv[0]);
                return 1;
            }
            listing = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            printf("usage: %s [-r] [--base ADDRESS] [--entry ADDRESS] [-b] [--large-image] [-o out.k3|out.k3b] [-l listing.lst] in.s\n", argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "%s: unknown option '%s'\n", argv[0], argv[i]);
            return 1;
        } else if (input == NULL) {
            input = argv[i];
        } else if (output == NULL) {
            output = argv[i];
        } else {
            fprintf(stderr, "usage: %s [-r] [--base ADDRESS] [--entry ADDRESS] [-b] [--large-image] [-o out.k3|out.k3b] [-l listing.lst] in.s\n",
                    argv[0]);
            return 1;
        }
    }

    if (input == NULL) {
        fprintf(stderr, "usage: %s [-r] [--base ADDRESS] [--entry ADDRESS] [-b] [--large-image] [-o out.k3|out.k3b] [-l listing.lst] in.s\n",
                argv[0]);
        return 1;
    }

    char default_output[4096];
    if (output == NULL) {
        const char *ext = g_object_mode ? ".k3o" : (binary_mode ? ".k3b" : ".k3");
        size_t ext_len = strlen(ext);
        size_t len = strlen(input);
        if (len > 2 && strcmp(input + len - 2, ".s") == 0) {
            if (len - 2 + ext_len + 1 > sizeof(default_output)) {
                fprintf(stderr, "%s: input path too int64_t\n", argv[0]);
                return 1;
            }
            memcpy(default_output, input, len - 2);
            memcpy(default_output + len - 2, ext, ext_len + 1);
        } else {
            if (len + ext_len + 1 > sizeof(default_output)) {
                fprintf(stderr, "%s: input path too int64_t\n", argv[0]);
                return 1;
            }
            memcpy(default_output, input, len);
            memcpy(default_output + len, ext, ext_len + 1);
        }
        output = default_output;
    }

    size_t out_len = strlen(output);
    if (out_len >= 4 && strcmp(output + out_len - 4, ".k3b") == 0) {
        binary_mode = true;
    }
    if (g_object_mode && (g_load_base || g_entry_set || binary_mode)) {
        fprintf(stderr, "relocatable objects require base zero and no executable entry/binary mode\n");
        return 1;
    }

    if (large_image && !binary_mode) {
        fprintf(stderr, "--large-image requires a final binary image\n");
        return 1;
    }
    init_assembler(&as, input);
    as.word_limit = large_image ? K3_LARGE_IMAGE_WORDS : K3_IMAGE_MAX_WORDS;
    as.alignment = 1;

    /* Pass 1: collect labels and calculate layout */
    pc = (int64_t)g_load_base;
    if (!run_pass(&as, input, 1, &pc, 0) || as.errors > 0) {
        destroy_assembler(&as);
        return 1;
    }
    for (size_t i = 0; i < as.ndeclarations; ++i) {
        if (as.declarations[i].exported && find_label(&as, as.declarations[i].name) < 0)
            report(&as, 0, "exported symbol is not defined in this unit");
    }
    if (as.errors) { destroy_assembler(&as); return 1; }

    /* Allocate only the measured payload. Enforce this tighter bound in
     * pass two as well, even if an included source changes between passes. */
    as.word_limit = pc - (int64_t)g_load_base;
    as.words = malloc((size_t)(as.word_limit ? as.word_limit : 1) * sizeof(*as.words));
    if (!as.words) {
        fprintf(stderr, "cannot allocate assembler image storage\n");
        destroy_assembler(&as);
        return 1;
    }

    /* Pass 2: generate code */
    if (listing != NULL) {
        g_list_file = fopen(listing, "w");
        if (g_list_file == NULL) {
            fprintf(stderr, "%s: cannot open listing file\n", listing);
            destroy_assembler(&as);
            return 1;
        }
    }

    pc = (int64_t)g_load_base;
    as.nwords = 0;
    as.path = input;
    if (!run_pass(&as, input, 2, &pc, 0) || as.errors > 0) {
        if (g_list_file != NULL) {
            fclose(g_list_file);
        }
        destroy_assembler(&as);
        return 1;
    }

    if (g_list_file != NULL) {
        fclose(g_list_file);
    }

    bool written = g_object_mode ? write_object(output, &as) :
        k3_image_write_at(output, as.words, (size_t)as.nwords, g_load_base,
                          g_entry_set ? g_entry : g_load_base, binary_mode);
    destroy_assembler(&as);
    return written ? 0 : 1;
}
