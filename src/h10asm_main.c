#include "hitac10.h"
#include "h10_hal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SYMS     2048
#define MAX_SYM_LEN  32
#define MAX_LINE_LEN 256

typedef struct {
    char     name[MAX_SYM_LEN];
    int32_t  value;
} sym_t;

typedef struct {
    sym_t    syms[MAX_SYMS];
    int      sym_count;
    uint16_t mem[H10_MEM_WORDS];
    bool     used[H10_MEM_WORDS];
    uint32_t pc;
    uint16_t min_addr;
    uint16_t max_addr;
    bool     has_code;
    uint16_t entry;
    bool     has_entry;
    int      errors;
} asm_state_t;

static void str_upper(char *s) {
    for (; *s; ++s) *s = (char)toupper((unsigned char)*s);
}

static int sym_find(const asm_state_t *st, const char *name) {
    for (int i = 0; i < st->sym_count; ++i) {
        if (strcmp(st->syms[i].name, name) == 0) return i;
    }
    return -1;
}

static bool sym_set(asm_state_t *st, const char *name, int32_t val, int line_no) {
    int idx = sym_find(st, name);
    if (idx >= 0) {
        st->syms[idx].value = val;
        return true;
    }
    if (st->sym_count >= MAX_SYMS) {
        h10_errf("line %d: symbol table full (max %d)\n", line_no, MAX_SYMS);
        st->errors++;
        return false;
    }
    strncpy(st->syms[st->sym_count].name, name, MAX_SYM_LEN - 1);
    st->syms[st->sym_count].name[MAX_SYM_LEN - 1] = '\0';
    st->syms[st->sym_count].value = val;
    st->sym_count++;
    return true;
}

typedef struct {
    const char *name;
    uint8_t     kind;   /* 1=mem, 2=shift, 3=fixed, 4=io, 5=pseudo */
    uint16_t    code;
} op_def_t;

static const op_def_t g_ops[] = {
    {"L",      1, H10_OP_L},    {"A",      1, H10_OP_A},
    {"S",      1, H10_OP_S},    {"N",      1, H10_OP_N},
    {"X",      1, H10_OP_X},    {"O",      1, H10_OP_O},
    {"ST",     1, H10_OP_ST},   {"B",      1, H10_OP_B},
    {"BAL",    1, H10_OP_BAL},  {"KCT",    1, H10_OP_KCT},
    {"SE",     1, H10_OP_SE},   {"LE",     1, H10_OP_LE},
    {"LD",     1, H10_OP_LD},   {"AD",     1, H10_OP_AD},
    {"SD",     1, H10_OP_SD},   {"M",      1, H10_OP_M},
    {"D",      1, H10_OP_D},    {"STE",    1, H10_OP_STE},
    {"STD",    1, H10_OP_STD},
    {"SRL",    2, H10_OP_SRL},  {"SLL",    2, H10_OP_SLL},
    {"SRA",    2, H10_OP_SRA},  {"SLA",    2, H10_OP_SLA},
    {"SRDL",   2, H10_OP_SRDL}, {"SLDL",   2, H10_OP_SLDL},
    {"SRDA",   2, H10_OP_SRDA}, {"SLDA",   2, H10_OP_SLDA},
    {"NE",     3, 0x6800u},     {"NOP",    3, 0x6800u},
    {"LCAR",   3, 0x6900u},     {"SCAR",   3, 0x6A00u},
    {"LDSW",   3, 0x6B00u},     {"SIM",    3, 0x6C00u},
    {"RIM",    3, 0x6D00u},     {"HLT",    3, 0x6F00u},
    {"HALT",   3, 0x6F00u},     {"KNC",    3, 0x6841u},
    {"KZC",    3, 0x6861u},     {"KZA",    3, 0x6842u},
    {"KNA",    3, 0x6862u},     {"KMA",    3, 0x6844u},
    {"KPA",    3, 0x6864u},     {"KPE",    3, 0x6888u},
    {"KME",    3, 0x6884u},     {"KAE",    3, 0x6882u},
    {"KOE",    3, 0x6881u},     {"KPEC",   3, 0x68C8u},
    {"KMEC",   3, 0x68C4u},     {"KAEC",   3, 0x68C2u},
    {"KOEC",   3, 0x68C1u},     {"KPE,R",  3, 0x68A8u},
    {"KME,R",  3, 0x68A4u},     {"KAE,R",  3, 0x68A2u},
    {"KOE,R",  3, 0x68A1u},     {"KPEC,R", 3, 0x68E8u},
    {"KMEC,R", 3, 0x68E4u},     {"KAEC,R", 3, 0x68E2u},
    {"KOEC,R", 3, 0x68E1u},
    {"KTR",    4, 0x7021u},     {"RTR",    4, 0x7022u},
    {"STR",    4, 0x7024u},     {"DTR",    4, 0x7028u},
    {"KTP",    4, 0x7041u},     {"CTP",    4, 0x7042u},
    {"WTP",    4, 0x7044u},     {"DTP",    4, 0x7048u},
    {"KTI",    4, 0x7061u},     {"STI",    4, 0x7062u},
    {"RTI",    4, 0x7064u},     {"RTIF",   4, 0x7066u},
    {"KTO",    4, 0x7081u},     {"CTO",    4, 0x7082u},
    {"WTO",    4, 0x7084u},
    {"ORG",    5, 1},           {"EQU",    5, 2},
    {"DC",     5, 3},           {"DS",     5, 4},
    {"BSS",    5, 4},           {"END",    5, 5},
    {NULL,     0, 0}
};

static const op_def_t *find_op(const char *tok) {
    for (int i = 0; g_ops[i].name != NULL; ++i) {
        if (strcmp(g_ops[i].name, tok) == 0) return &g_ops[i];
    }
    return NULL;
}

static const char *skip_ws(const char *p) {
    while (*p && (*p == ' ' || *p == '\t')) p++;
    return p;
}

static bool parse_atom(const asm_state_t *st, const char **pp, int pass, int32_t *out) {
    const char *p = skip_ws(*pp);
    if (*p == '\0') return false;

    if (*p == '*') {
        *out = (int32_t)st->pc;
        *pp = p + 1;
        return true;
    }
    if ((p[0] == 'X' || p[0] == 'x') && (p[1] == '"' || p[1] == '\'')) {
        char q = p[1];
        char *end = NULL;
        long v = strtol(p + 2, &end, 16);
        if (!end || *end != q) return false;
        *out = (int32_t)v;
        *pp = end + 1;
        return true;
    }
    if ((p[0] == 'B' || p[0] == 'b') && (p[1] == '"' || p[1] == '\'')) {
        char q = p[1];
        p += 2;
        int32_t v = 0;
        while (*p == '0' || *p == '1') {
            v = (v << 1) | (*p - '0');
            p++;
        }
        if (*p != q) return false;
        *out = v;
        *pp = p + 1;
        return true;
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        char *end = NULL;
        long v = strtol(p + 2, &end, 16);
        if (end == p + 2) return false;
        *out = (int32_t)v;
        *pp = end;
        return true;
    }
    if (p[0] == '$') {
        char *end = NULL;
        long v = strtol(p + 1, &end, 16);
        if (end == p + 1) return false;
        *out = (int32_t)v;
        *pp = end;
        return true;
    }
    if (p[0] == '\'' && p[1] != '\0' && p[2] == '\'') {
        *out = (unsigned char)p[1];
        *pp = p + 3;
        return true;
    }
    if (isdigit((unsigned char)*p)) {
        char *end = NULL;
        long v = strtol(p, &end, 10);
        *out = (int32_t)v;
        *pp = end;
        return true;
    }
    if (isalpha((unsigned char)*p) || *p == '_') {
        char name[MAX_SYM_LEN];
        size_t n = 0;
        while (isalnum((unsigned char)*p) || *p == '_') {
            if (n + 1 < sizeof(name)) name[n++] = (char)toupper((unsigned char)*p);
            p++;
        }
        name[n] = '\0';
        int idx = sym_find(st, name);
        if (idx >= 0) {
            *out = st->syms[idx].value;
            *pp = p;
            return true;
        }
        if (pass == 1) {
            *out = 0;
            *pp = p;
            return true;
        }
        return false;
    }
    return false;
}

static bool eval_expr(const asm_state_t *st, const char **pp, int pass, int32_t *out) {
    const char *p = skip_ws(*pp);
    int32_t sign = 1;
    if (*p == '+') { p++; }
    else if (*p == '-') { sign = -1; p++; }

    int32_t acc = 0;
    if (!parse_atom(st, &p, pass, &acc)) return false;
    acc *= sign;

    while (true) {
        p = skip_ws(p);
        if (*p == '+' || *p == '-') {
            int32_t s = (*p == '+') ? 1 : -1;
            p++;
            int32_t rhs = 0;
            if (!parse_atom(st, &p, pass, &rhs)) return false;
            acc += s * rhs;
        } else {
            break;
        }
    }
    *out = acc;
    *pp = p;
    return true;
}

static void emit_word(asm_state_t *st, uint16_t w, int pass, int line_no) {
    if (st->pc >= H10_MEM_WORDS) {
        if (pass == 2) {
            h10_errf("line %d: address out of 32KW (64KB, 0000..7FFF) range\n", line_no);
            st->errors++;
        }
        return;
    }
    if (pass == 2) {
        uint16_t addr = (uint16_t)st->pc;
        st->mem[addr] = w;
        st->used[addr] = true;
        if (!st->has_code) {
            st->min_addr = addr;
            st->max_addr = addr;
            st->has_code = true;
        } else {
            if (addr < st->min_addr) st->min_addr = addr;
            if (addr > st->max_addr) st->max_addr = addr;
        }
    }
    st->pc++;
}

static void strip_comment(char *line) {
    bool in_dq = false, in_sq = false;
    if (line[0] == '*') { line[0] = '\0'; return; }
    for (char *p = line; *p; ++p) {
        if (*p == '"' && !in_sq) in_dq = !in_dq;
        else if (*p == '\'' && !in_dq) in_sq = !in_sq;
        else if (!in_dq && !in_sq) {
            if (*p == ';' || (*p == '/' && p[1] == '/')) {
                *p = '\0';
                return;
            }
        }
    }
}

typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} strbuf_t;

static void sb_append(strbuf_t *sb, const char *s) {
    size_t n = strlen(s);
    if (sb->len + n + 1 > sb->cap) {
        size_t nc = (sb->cap == 0) ? 2048u : sb->cap * 2u;
        while (nc < sb->len + n + 1) nc *= 2u;
        char *nb = (char *)realloc(sb->buf, nc);
        if (!nb) return;
        sb->buf = nb;
        sb->cap = nc;
    }
    memcpy(sb->buf + sb->len, s, n + 1);
    sb->len += n;
}

static void assemble_pass(asm_state_t *st, const char *src, int pass, strbuf_t *lst) {
    st->pc = 0;
    const char *cur = src;
    int line_no = 0;

    while (*cur) {
        line_no++;
        const char *eol = strchr(cur, '\n');
        size_t raw_len = eol ? (size_t)(eol - cur) : strlen(cur);
        if (raw_len >= MAX_LINE_LEN) raw_len = MAX_LINE_LEN - 1;

        char orig[MAX_LINE_LEN];
        memcpy(orig, cur, raw_len);
        orig[raw_len] = '\0';
        if (raw_len > 0 && orig[raw_len - 1] == '\r') orig[raw_len - 1] = '\0';

        cur = eol ? (eol + 1) : (cur + strlen(cur));

        char work[MAX_LINE_LEN];
        strcpy(work, orig);
        strip_comment(work);

        const char *p = skip_ws(work);
        if (*p == '\0') {
            if (pass == 2 && lst) {
                char lbuf[MAX_LINE_LEN + 32];
                snprintf(lbuf, sizeof(lbuf), "%04X       %s\n", (unsigned)(st->pc & 0xFFFFu), orig);
                sb_append(lst, lbuf);
            }
            continue;
        }

        char tok1[MAX_SYM_LEN];
        size_t n1 = 0;
        const char *p1 = p;
        while (*p1 && *p1 != ' ' && *p1 != '\t') {
            if (n1 + 1 < sizeof(tok1)) tok1[n1++] = *p1;
            p1++;
        }
        tok1[n1] = '\0';
        bool has_colon = (n1 > 0 && tok1[n1 - 1] == ':');
        if (has_colon) tok1[--n1] = '\0';
        str_upper(tok1);

        char label[MAX_SYM_LEN] = "";
        char opstr[MAX_SYM_LEN] = "";
        const char *oper = NULL;

        const op_def_t *od = has_colon ? NULL : find_op(tok1);
        if (od) {
            strcpy(opstr, tok1);
            oper = skip_ws(p1);
        } else {
            strcpy(label, tok1);
            const char *p2 = skip_ws(p1);
            if (*p2 == '\0') {
                if (pass == 1) sym_set(st, label, (int32_t)st->pc, line_no);
                if (pass == 2 && lst) {
                    char lbuf[MAX_LINE_LEN + 32];
                    snprintf(lbuf, sizeof(lbuf), "%04X       %s\n", (unsigned)(st->pc & 0xFFFFu), orig);
                    sb_append(lst, lbuf);
                }
                continue;
            }
            size_t n2 = 0;
            while (*p2 && *p2 != ' ' && *p2 != '\t') {
                if (n2 + 1 < sizeof(opstr)) opstr[n2++] = *p2;
                p2++;
            }
            opstr[n2] = '\0';
            str_upper(opstr);
            od = find_op(opstr);
            oper = skip_ws(p2);
        }

        if (label[0] != '\0' && !(od && od->kind == 5 && od->code == 2)) {
            if (pass == 1) sym_set(st, label, (int32_t)st->pc, line_no);
        }

        if (!od) {
            if (pass == 2) {
                h10_errf("line %d: unknown mnemonic '%s'\n", line_no, opstr);
                st->errors++;
            }
            continue;
        }

        uint16_t line_pc = (uint16_t)(st->pc & H10_MEM_MASK);
        uint16_t first_word = 0;
        bool emitted = false;

        if (od->kind == 5) {
            if (od->code == 1) { /* ORG */
                int32_t v = 0;
                const char *ep = oper;
                if (!eval_expr(st, &ep, pass, &v) || v < 0 || v >= (int32_t)H10_MEM_WORDS) {
                    if (pass == 2) { h10_errf("line %d: invalid ORG (allowed 0000..7FFF)\n", line_no); st->errors++; }
                } else {
                    st->pc = (uint32_t)v;
                    line_pc = (uint16_t)v;
                }
            } else if (od->code == 2) { /* EQU */
                int32_t v = 0;
                const char *ep = oper;
                if (label[0] == '\0' || !eval_expr(st, &ep, pass, &v)) {
                    if (pass == 2) { h10_errf("line %d: invalid EQU\n", line_no); st->errors++; }
                } else if (pass == 1) {
                    sym_set(st, label, v, line_no);
                }
            } else if (od->code == 3) { /* DC */
                const char *ep = oper;
                while (*ep) {
                    ep = skip_ws(ep);
                    if (*ep == '"') {
                        ep++;
                        while (*ep && *ep != '"') {
                            uint16_t ch = (unsigned char)*ep++;
                            if (ch == '\\' && *ep) {
                                char e = *ep++;
                                if (e == 'n') ch = '\n';
                                else if (e == 'r') ch = '\r';
                                else if (e == 't') ch = '\t';
                                else if (e == '0') ch = 0;
                                else ch = (unsigned char)e;
                            }
                            if (!emitted) { first_word = ch; emitted = true; }
                            emit_word(st, ch, pass, line_no);
                        }
                        if (*ep == '"') ep++;
                    } else {
                        int32_t v = 0;
                        if (!eval_expr(st, &ep, pass, &v)) {
                            if (pass == 2) { h10_errf("line %d: invalid DC expr\n", line_no); st->errors++; }
                            break;
                        }
                        uint16_t w = (uint16_t)(v & 0xFFFF);
                        if (!emitted) { first_word = w; emitted = true; }
                        emit_word(st, w, pass, line_no);
                    }
                    ep = skip_ws(ep);
                    if (*ep == ',') ep++;
                    else break;
                }
            } else if (od->code == 4) { /* DS / BSS */
                int32_t cnt = 0;
                const char *ep = oper;
                if (!eval_expr(st, &ep, pass, &cnt) || cnt < 0 ||
                    st->pc + (uint32_t)cnt > H10_MEM_WORDS) {
                    if (pass == 2) { h10_errf("line %d: invalid DS count\n", line_no); st->errors++; }
                } else {
                    for (int32_t i = 0; i < cnt; ++i) emit_word(st, 0, pass, line_no);
                }
            } else if (od->code == 5) { /* END */
                if (*oper) {
                    int32_t v = 0;
                    const char *ep = oper;
                    if (eval_expr(st, &ep, pass, &v)) {
                        st->entry = (uint16_t)(v & H10_MEM_MASK);
                        st->has_entry = true;
                    } else if (pass == 2) {
                        h10_errf("line %d: invalid END symbol\n", line_no);
                        st->errors++;
                    }
                }
                if (pass == 2 && lst) {
                    char lbuf[MAX_LINE_LEN + 32];
                    snprintf(lbuf, sizeof(lbuf), "%04X       %s\n", line_pc, orig);
                    sb_append(lst, lbuf);
                }
                break;
            }
        } else if (od->kind == 1) {
            bool ind = false;
            const char *ep = skip_ws(oper);
            if (ep[0] == '@' ) {
                ind = true; ep++;
            } else if (ep[0] == ',' && (ep[1] == 'I' || ep[1] == 'i')) {
                ind = true; ep += 2;
            } else if ((ep[0] == 'I' || ep[0] == 'i') && ep[1] == ',') {
                ind = true; ep += 2;
            }
            int32_t target = 0;
            if (!eval_expr(st, &ep, pass, &target)) {
                if (pass == 2) {
                    h10_errf("line %d: invalid operand '%s'\n", line_no, oper);
                    st->errors++;
                }
            }
            ep = skip_ws(ep);
            if (ep[0] == ',' && (ep[1] == 'I' || ep[1] == 'i')) ind = true;

            uint16_t w = (uint16_t)(od->code << 11);
            if (ind) w |= 0x0400u;

            if (pass == 2) {
                if (target < 0 || target >= (int32_t)H10_MEM_WORDS) {
                    h10_errf("line %d: address 0x%X out of 32KW (0000..7FFF) range\n",
                             line_no, (unsigned)target);
                    st->errors++;
                } else {
                    uint16_t t = (uint16_t)target;
                    uint16_t cur_page = line_pc & H10_PAGE_MASK;
                    if ((t & H10_PAGE_MASK) == 0u) {
                        w |= (t & H10_OFF_MASK);
                    } else if ((t & H10_PAGE_MASK) == cur_page) {
                        w |= 0x0200u | (t & H10_OFF_MASK);
                    } else {
                        h10_errf("line %d: target 0x%04X unreachable from page 0x%04X (use indirect ,I)\n",
                                 line_no, t, cur_page);
                        st->errors++;
                    }
                }
            }
            first_word = w;
            emitted = true;
            emit_word(st, w, pass, line_no);
        } else if (od->kind == 2) {
            int32_t n = 1;
            const char *ep = skip_ws(oper);
            if (*ep) {
                if (!eval_expr(st, &ep, pass, &n) || n < 1 || n > 16) {
                    if (pass == 2) {
                        h10_errf("line %d: shift count must be 1..16\n", line_no);
                        st->errors++;
                    }
                    n = 1;
                }
            }
            uint16_t w = (uint16_t)((od->code << 11) | ((uint16_t)(n & 0x0F)));
            first_word = w;
            emitted = true;
            emit_word(st, w, pass, line_no);
        } else if (od->kind == 3) {
            uint16_t w = od->code;
            const char *ep = skip_ws(oper);
            if (ep[0] == ',' && (ep[1] == 'R' || ep[1] == 'r')) {
                w |= 0x0020u;
            }
            first_word = w;
            emitted = true;
            emit_word(st, w, pass, line_no);
        } else if (od->kind == 4) {
            uint16_t w = od->code;
            const char *ep = skip_ws(oper);
            if (ep[0] == ',' && (ep[1] == 'C' || ep[1] == 'c')) {
                w |= 0x0010u;
            }
            first_word = w;
            emitted = true;
            emit_word(st, w, pass, line_no);
        }

        if (pass == 2 && lst) {
            char lbuf[MAX_LINE_LEN + 32];
            if (emitted) snprintf(lbuf, sizeof(lbuf), "%04X %04X  %s\n", line_pc, first_word, orig);
            else         snprintf(lbuf, sizeof(lbuf), "%04X       %s\n", line_pc, orig);
            sb_append(lst, lbuf);
        }
    }
}

static void print_usage(void) {
    h10_out_str(
        "Usage: h10asm <input.asm> [-o <output.bin>] [-l <list.lst>] [options]\n"
        "  -o <file>   Output binary path (default: out.bin)\n"
        "  -l <file>   Write assembly listing & symbol table\n"
        "  --raw       Output raw 16-bit big-endian binary (from min..max addr)\n"
        "  --raw32kw   Output full 32K-word (64KB) raw binary image (alias: --raw64k)\n"
        "  --le        Little-endian word order (with --raw/--raw32kw)\n"
    );
}

static int app_run(int argc, char **argv) {
    const char *in_path = NULL;
    const char *out_path = "out.bin";
    const char *lst_path = NULL;
    bool raw_mode = false;
    bool raw_full = false;
    bool le_mode = false;

    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(a, "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(a, "-l") == 0 && i + 1 < argc) {
            lst_path = argv[++i];
        } else if (strcmp(a, "--raw") == 0) {
            raw_mode = true;
        } else if (strcmp(a, "--raw32kw") == 0 || strcmp(a, "--raw64k") == 0) {
            raw_mode = true;
            raw_full = true;
        } else if (strcmp(a, "--le") == 0) {
            le_mode = true;
        } else if (a[0] == '-') {
            h10_errf("h10asm: unknown option '%s'\n", a);
            return 1;
        } else {
            in_path = a;
        }
    }

    if (!in_path) {
        print_usage();
        return 1;
    }

    uint8_t *src = NULL;
    size_t src_len = 0;
    if (h10_read_file(in_path, &src, &src_len) != 0) {
        h10_errf("h10asm: cannot read '%s'\n", in_path);
        return 1;
    }

    asm_state_t *st = (asm_state_t *)calloc(1, sizeof(asm_state_t));
    if (!st) {
        free(src);
        h10_errf("h10asm: out of memory\n");
        return 1;
    }

    strbuf_t lst = {NULL, 0, 0};
    assemble_pass(st, (const char *)src, 1, NULL);
    assemble_pass(st, (const char *)src, 2, lst_path ? &lst : NULL);
    free(src);

    if (st->errors > 0) {
        h10_errf("h10asm: %d error(s), assembly failed.\n", st->errors);
        free(lst.buf);
        free(st);
        return 1;
    }

    uint16_t org   = st->has_code ? st->min_addr : 0;
    uint16_t count = st->has_code ? (uint16_t)(st->max_addr - st->min_addr + 1u) : 0;
    uint16_t entry = st->has_entry ? st->entry : org;

    int wrc = 0;
    if (raw_full) {
        wrc = h10_bin_save_raw(out_path, st->mem, 0, H10_MEM_WORDS, le_mode);
    } else if (raw_mode) {
        wrc = h10_bin_save_raw(out_path, st->mem, org, count, le_mode);
    } else {
        wrc = h10_bin_save_h10x(out_path, st->mem, org, entry, count);
    }

    if (wrc != 0) {
        h10_errf("h10asm: failed to write '%s'\n", out_path);
        free(lst.buf);
        free(st);
        return 1;
    }

    if (lst_path && lst.buf) {
        sb_append(&lst, "\n; --- Symbol Table ---\n");
        for (int i = 0; i < st->sym_count; ++i) {
            char sline[64];
            snprintf(sline, sizeof(sline), "; %-16s = %04X\n",
                     st->syms[i].name, (uint16_t)(st->syms[i].value & 0xFFFF));
            sb_append(&lst, sline);
        }
        h10_write_file(lst_path, (const uint8_t *)lst.buf, lst.len);
    }

    h10_outf("h10asm: %s -> %s (org=%04X, entry=%04X, %u words, %d symbols)\n",
             in_path, out_path, org, entry, (unsigned)count, st->sym_count);

    free(lst.buf);
    free(st);
    return 0;
}

#ifdef HITAC10_HOST_CLI
int main(int argc, char **argv) {
    h10_hal_init(NULL);
    return app_run(argc, argv);
}
#else
#include "sgx_api.h"
int sgx_main(const sgx_api_t *api, int argc, char **argv) {
    h10_hal_init(api);
    return app_run(argc, argv);
}
#endif
