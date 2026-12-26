/* tinybasic.c — Compact Integer REPL TinyBASIC for HITAC 10 & host C99
 *
 * REPL  : <line#> [text], NEW, LIST, RUN, BYE, immediate mode
 * Stmts : [LET] v=e, PRINT ("s"|CHR(e)|e [;|,]), INPUT v,
 *         IF e rel e [THEN] stmt|line, GOTO e, GOSUB e, RETURN,
 *         REM / ', END, ':' statement separator
 * Expr  : + - * / % unary- () @(e) A..Z decimal (16-bit signed)
 */
#ifdef __HITAC10__
int getchar(void);
int putchar(int c);
int puts(const char *s);
void putint(int v);
char *strcpy(char *d, const char *s);
void *memset(void *d, int c, unsigned int n);
#else
#include <stdio.h>
#include <string.h>
static void putint(int v) { printf("%d", v); }
#endif

#define NLINES 96
#define LSIZE  64
#define NARRY  1024
#define GSTK   32

static int   lnum[NLINES];
static char *lptr[NLINES];
static char  pool[NLINES * LSIZE];
static int   nlin, pnext;

static int   var[26], arr[NARRY];
static int   gi[GSTK], gsp;
static char *gp[GSTK];

static char  ibuf[LSIZE];
static char *cp;
static int   ci, run;

/* 0=PRINT 1=IF 2=GOTO 3=GOSUB 4=RETURN 5=INPUT 6=END 7=LET 8=REM
 * 9=RUN 10=LIST 11=NEW 12=BYE 13=THEN 14=CHR */
static const char kwtbl[] =
    "PRINT\0IF\0GOTO\0GOSUB\0RETURN\0INPUT\0END\0LET\0REM\0"
    "RUN\0LIST\0NEW\0BYE\0THEN\0CHR\0";

static int sk(void) {
    char *p = cp;
    while (*p == ' ') p++;
    cp = p;
    return (unsigned char)*p;
}
#define SK() (*cp == ' ' ? sk() : (int)(unsigned char)*cp)

static void die(void) {
    if (run) { run = 0; puts("?ERR"); }
    cp = "";
}

static int kw(void) {
    const char *t = kwtbl;
    char *s = cp;
    int id = 0;
    while (*t) {
        char *p = s;
        if (*p == *t) while (*t && *p == *t) { p++; t++; }
        if (!*t && (*p < 'A' || *p > 'Z')) { cp = p; return id; }
        while (*t++) {}
        id++;
    }
    return -1;
}

static int pnum(void) {
    char *p = cp;
    int v = 0;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    cp = p;
    return v;
}

static int expr(void);

static int *lval(void) {
    int c = sk();
    if (c == '@') {
        cp += 2; /* skip '@(' */
        c = expr();
        if (sk() == ')') cp++;
        if (c < 0 || c >= NARRY) { die(); return arr; }
        return arr + c;
    }
    c -= 'A';
    if (c >= 0 && c < 26) { cp++; return var + c; }
    die();
    return var;
}

static int fac(void) {
    int c = SK(), v;
    if (c >= 'A' && c <= 'Z') { cp++; return var[c - 'A']; }
    if (c >= '0' && c <= '9') return pnum();
    if (c == '-') { cp++; return -fac(); }
    if (c == '(') { cp++; v = expr(); if (SK() == ')') cp++; return v; }
    return *lval();
}

static int term(void) {
    int v = fac(), op, d;
    for (;;) {
        op = SK();
        if (op != '*' && op != '/' && op != '%') return v;
        cp++; d = fac();
        if (op == '*') v *= d;
        else if (!d) { die(); return 0; }
        else v = (op == '/') ? (v / d) : (v % d);
    }
}

static int expr(void) {
    int v = term(), op;
    for (;;) {
        op = SK();
        if (op != '+' && op != '-') return v;
        cp++;
        v = (op == '+') ? (v + term()) : (v - term());
    }
}

static void jto(int ln) {
    int i, n = nlin;
    for (i = 0; i < n; i++) {
        if (lnum[i] == ln) { ci = i; cp = lptr[i]; return; }
    }
    die();
}

static void store(int ln, const char *s) {
    int p = 0, i, n = nlin;
    while (p < n && lnum[p] < ln) p++;
    if (p < n && lnum[p] == ln) {
        if (*s) { strcpy(lptr[p], s); return; }
        for (i = p; i + 1 < n; i++) { lnum[i] = lnum[i + 1]; lptr[i] = lptr[i + 1]; }
        nlin = n - 1;
        return;
    }
    if (!*s || n >= NLINES || pnext >= NLINES) return;
    for (i = n; i > p; i--) { lnum[i] = lnum[i - 1]; lptr[i] = lptr[i - 1]; }
    lnum[p] = ln;
    lptr[p] = pool + pnext++ * LSIZE;
    strcpy(lptr[p], s);
    nlin = n + 1;
}

static int rline(char *b) {
    int n = 0, c, q = 0;
    for (;;) {
        c = getchar();
        if (c < 0 || c == 4 || c == 0) { if (!n) return -1; break; }
        if (c == '\r') continue;
        if (c == '\n') break;
        if (c == 8 || c == 127) { if (n) n--; continue; }
        if (c == '"') q = !q;
        if (!q && c >= 'a' && c <= 'z') c -= 32;
        if (c == '\t') c = ' ';
        if (n + 1 < LSIZE) b[n++] = (char)c;
    }
    b[n] = 0;
    return n;
}

static void stmt(void) {
    int c = SK(), k;
    if (!c || c == '\'') { cp = ""; return; }
    if (c >= 'A' && c <= 'Z' && cp[1] == '=') { cp += 2; var[c - 'A'] = expr(); return; }
    if (c == '@') { int *p = lval(); if (SK() != '=') { die(); return; } cp++; *p = expr(); return; }
    if (c == 'I' && cp[1] == 'F' && cp[2] == ' ') { cp += 3; k = 1; }
    else if (c == 'G' && cp[1] == 'O' && cp[2] == 'T' && cp[3] == 'O' && cp[4] == ' ') { cp += 5; k = 2; }
    else k = kw();
    switch (k) {
        case 8: /* REM */
            cp = "";
            return;
        case 0: { /* PRINT */
            int nl = 1;
            while ((c = sk()) != 0 && c != ':') {
                nl = 1;
                if (c == '"') {
                    char *p = cp + 1;
                    while (*p && *p != '"') putchar((unsigned char)*p++);
                    cp = *p ? p + 1 : p;
                } else if (kw() == 14) { /* CHR(e) */
                    if (sk() == '(') cp++;
                    putchar(expr() & 255);
                    if (sk() == ')') cp++;
                } else {
                    putint(expr());
                }
                c = sk();
                if (c == ';' || c == ',') {
                    cp++; nl = 0;
                    if (c == ',') putchar(' ');
                } else break;
            }
            if (nl) putchar('\n');
            return;
        }
        case 1: { /* IF */
            int a = expr(), m = 0, b;
            char *p;
            sk(); p = cp;
            while (*p >= '<' && *p <= '>') { m |= 1 << (*p++ - '<'); }
            cp = p; b = expr();
            if (!((a < b ? 1 : (a == b ? 2 : 4)) & m)) { cp = ""; return; }
            c = SK();
            if (c < '0' || c > '9') { if (kw() == 13) c = SK(); }
            if (c >= '0' && c <= '9') jto(pnum());
            else stmt();
            return;
        }
        case 2: { int t = SK(); jto((t >= '0' && t <= '9') ? pnum() : expr()); return; } /* GOTO */
        case 3: { /* GOSUB */
            int t = expr();
            if (gsp >= GSTK) { die(); return; }
            gi[gsp] = ci; gp[gsp++] = cp;
            jto(t);
            return;
        }
        case 4: /* RETURN */
            if (!gsp) { die(); return; }
            ci = gi[--gsp]; cp = gp[gsp];
            return;
        case 5: { /* INPUT */
            int *p = lval();
            char nb[24], *sc = cp;
            if (rline(nb) >= 0) { cp = nb; *p = expr(); }
            cp = sc;
            return;
        }
        case 6: run = 0; return; /* END */
        default: { /* LET or implicit assign */
            int *p = lval();
            if (sk() != '=') { die(); return; }
            cp++; *p = expr();
            return;
        }
    }
}

int main(void) {
    int i, c, k;
    puts("TINYBASIC H10");
    puts("OK");
    while (rline(ibuf) >= 0) {
        ci = -1; cp = ibuf;
        c = sk();
        if (!c) { puts("OK"); continue; }
        if (c >= '0' && c <= '9') { i = pnum(); sk(); store(i, cp); continue; }
        k = kw();
        if (k == 11) { nlin = 0; pnext = 0; puts("OK"); continue; } /* NEW */
        if (k == 10) { /* LIST */
            for (i = 0; i < nlin; i++) { putint(lnum[i]); putchar(' '); puts(lptr[i]); }
            puts("OK"); continue;
        }
        if (k == 12) { puts("BYE"); break; } /* BYE */
        if (k == 9) { /* RUN */
            memset(var, 0, sizeof(var));
            memset(arr, 0, sizeof(arr));
            gsp = 0;
            if (!nlin) { puts("OK"); continue; }
            ci = 0; cp = lptr[0];
        } else {
            cp = ibuf;
        }
        run = 1;
        while (run) {
            stmt();
            if (!run) break;
            if (SK() == ':') { cp++; continue; }
            if (*cp) continue;
            if (ci < 0 || ++ci >= nlin) break;
            cp = lptr[ci];
        }
        puts("OK");
    }
    return 0;
}
