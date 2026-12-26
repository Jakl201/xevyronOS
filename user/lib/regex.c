/* <regex.h>. A pattern becomes a small program. It is run for all possibilities at the same time, one character of the text after the other, so that the time only
 * grows with the length of both and there is no pattern that takes for ever. Of the matches that begin first the longest one counts, as POSIX wants it. */
#define XEV_RAW
#include <xev.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <wctype.h>
#include <regex.h>

enum { CHAR, ANY, SET, SPLIT, JUMP, SAVE, BEGIN, END, WORD_EDGE, NO_EDGE, MATCH }; /* SPLIT: goes on at x and at y, x is preferred; both count from here */
struct step { int op, x, y; };
struct set { bool not; int n, cap, kinds, not_kinds; u32 (*r)[2]; }; /* ranges, and one bit for each class of names[] */
struct code { struct step *s; struct set *sets; int n, cap, nsets, groups; };
#define MOST 30000 /* steps */
static const char *const names[] = {"alnum", "alpha", "blank", "cntrl", "digit", "graph", "lower", "print", "punct", "space", "upper", "xdigit"};
enum { ALNUM = 1, SPACE = 1 << 9 };

/* ---- the pattern ---- */
struct parser { const char *p; struct code *c; int flags, error, depth; };
static bool ere(const struct parser *q) { return q->flags & REG_EXTENDED; }
static int fail(struct parser *q, int e) { if (!q->error) q->error = e; return 0; }
static u32 letter(const char **p, const char *end) { /* one character; what is not UTF-8 is a byte */
    const u8 *s = (const u8 *)*p;
    int n = *s < 0xC2 ? 0 : *s < 0xE0 ? 1 : *s < 0xF0 ? 2 : *s < 0xF5 ? 3 : 0;
    u32 c = n ? *s & (0x3Fu >> n) : *s;
    for (int i = 1; i <= n; i++) { if ((end && (const char *)s + i >= end) || (s[i] & 0xC0) != 0x80) { *p += 1; return *s | 0x80000000u; } c = c << 6 | (s[i] & 0x3F); }
    *p += n + 1;
    return n || *s < 0x80 ? c : *s | 0x80000000u;
}
static bool room(struct parser *q, int more) {
    struct code *c = q->c;
    if (q->error) return false;
    if (c->n + more > MOST) return fail(q, REG_ESPACE);
    if (c->n + more <= c->cap) return true;
    int cap = MAX(c->cap * 2, c->n + more + 16);
    struct step *s = realloc(c->s, (size_t)cap * sizeof *s);
    if (!s) return fail(q, REG_ESPACE);
    c->s = s; c->cap = cap;
    return true;
}
static void put(struct parser *q, int at, int op, int x, int y) { /* before what is there from at on. All jumps in it stay in it */
    if (!room(q, 1)) return;
    memmove(q->c->s + at + 1, q->c->s + at, (size_t)(q->c->n++ - at) * sizeof *q->c->s);
    q->c->s[at] = (struct step){op, x, y};
}
static void add(struct parser *q, int op, int x) { put(q, q->c->n, op, x, 0); }
static bool range(struct parser *q, struct set *s, u32 a, u32 b) {
    if (s->n == s->cap) { int cap = s->cap * 2 + 8; void *r = realloc(s->r, (size_t)cap * sizeof *s->r); if (!r) return fail(q, REG_ESPACE); s->r = r; s->cap = cap; }
    s->r[s->n][0] = a; s->r[s->n++][1] = b;
    return true;
}
static struct set *new_set(struct parser *q) {
    struct set *s = realloc(q->c->sets, (size_t)(q->c->nsets + 1) * sizeof *s);
    if (!s) { fail(q, REG_ESPACE); return NULL; }
    q->c->sets = s;
    add(q, SET, q->c->nsets);
    s += q->c->nsets++;
    *s = (struct set){0};
    return s;
}
static u32 element(struct parser *q) { /* a character in [], also as [.x.] or [=x=] */
    char k = q->p[1];
    if (*q->p != '[' || (k != '.' && k != '=')) return letter(&q->p, NULL);
    q->p += 2;
    if (!*q->p) { fail(q, REG_EBRACK); return 0; }
    u32 c = letter(&q->p, NULL);
    if (*q->p != k || q->p[1] != ']') { fail(q, REG_ECOLLATE); return 0; }
    q->p += 2;
    return c;
}
static void bracket(struct parser *q) {
    struct set *s = new_set(q);
    if (!s) return;
    if (*q->p == '^') { s->not = true; q->p++; }
    for (bool first = true; first || *q->p != ']'; first = false) {
        if (!*q->p) { fail(q, REG_EBRACK); return; }
        if (*q->p == '[' && q->p[1] == ':') {
            const char *e = strstr(q->p + 2, ":]");
            size_t i = 0, n = e ? (size_t)(e - q->p - 2) : 0;
            if (!e) { fail(q, REG_EBRACK); return; }
            while (i < ARRAY_LEN(names) && (strlen(names[i]) != n || memcmp(names[i], q->p + 2, n))) i++;
            if (i == ARRAY_LEN(names)) { fail(q, REG_ECTYPE); return; }
            s->kinds |= 1 << i;
            q->p = e + 2;
            continue;
        }
        u32 a = element(q), b = a;
        if (*q->p == '-' && q->p[1] && q->p[1] != ']') { q->p++; b = element(q); if (b < a) fail(q, REG_ERANGE); }
        if (q->error || !range(q, s, a, b)) return;
    }
    q->p++;
    if (s->not && q->flags & REG_NEWLINE) range(q, s, '\n', '\n');
}
static void either(struct parser *q);
static bool star(const struct parser *q) { return *q->p == '*' || (ere(q) && (*q->p == '+' || *q->p == '?')); }
static bool brace(const struct parser *q) { return ere(q) ? *q->p == '{' : *q->p == '\\' && q->p[1] == '{'; }
static int number(struct parser *q) { if (!isdigit((u8)*q->p)) return -1; int n = 0; while (isdigit((u8)*q->p)) { n = n * 10 + *q->p++ - '0'; if (n > 255) { fail(q, REG_BADBR); return 0; } } return n; }
static void copy(struct parser *q, int from, int n) { if (room(q, n)) { memcpy(q->c->s + q->c->n, q->c->s + from, (size_t)n * sizeof *q->c->s); q->c->n += n; } }
static void maybe(struct parser *q, int at) { put(q, at, SPLIT, 1, q->c->n - at + 1); }
static void again(struct parser *q, int at) { maybe(q, at); if (!q->error) { q->c->s[at].y++; add(q, JUMP, at - q->c->n); } }
static void repeat(struct parser *q, int at) {
    while (!q->error) {
        int n = q->c->n - at, lo, hi;
        if (star(q)) { char k = *q->p++; lo = k == '+'; hi = k == '?' ? 1 : -1; }
        else if (brace(q)) {
            q->p += ere(q) ? 1 : 2;
            lo = hi = number(q);
            if (*q->p == ',') { q->p++; hi = number(q); if (lo < 0) lo = 0; }
            if (q->error) return;
            if (lo < 0 || (hi >= 0 && hi < lo)) { fail(q, REG_BADBR); return; }
            if (!ere(q) && *q->p == '\\') q->p++;
            if (*q->p != '}') { fail(q, *q->p ? REG_BADBR : REG_EBRACE); return; }
            q->p++;
        } else return;
        if (!lo && !hi) { q->c->n = at; continue; }
        for (int i = 1; i < lo; i++) copy(q, at, n);
        if (hi < 0) { int last = lo ? q->c->n : at; if (lo) copy(q, at, n); if (!q->error) again(q, last); }
        else if (!lo) { /* x{0,3} is (x(x(x)?)?)?: each one may be the last */
            for (int i = 1; i < hi; i++) copy(q, at, n);
            for (int i = hi - 1; i >= 0 && !q->error; i--) maybe(q, at + i * n);
        } else {
            int from = q->c->n;
            for (int i = lo; i < hi; i++) copy(q, at, n);
            for (int i = hi - lo - 1; i >= 0 && !q->error; i--) maybe(q, from + i * n);
        }
    }
}
static bool ends(const struct parser *q) { return !*q->p || (ere(q) ? *q->p == '|' || (*q->p == ')' && q->depth) : *q->p == '\\' && (q->p[1] == '|' || (q->p[1] == ')' && q->depth))); }
static void row(struct parser *q) { /* one thing after the other */
    for (bool first = true; !q->error && !ends(q); first = false) {
        int at = q->c->n;
        char k = *q->p;
        if (ere(q) ? star(q) || brace(q) : false) { fail(q, REG_BADRPT); return; }
        if (k == '^' && (ere(q) || first)) { q->p++; add(q, BEGIN, 0); if (!ere(q) && *q->p == '*') { q->p++; at = q->c->n; add(q, CHAR, '*'); } else if (!ere(q)) continue; }
        else if (k == '$' && (ere(q) || !q->p[1] || (q->p[1] == '\\' && (q->p[2] == ')' || q->p[2] == '|')))) { q->p++; add(q, END, 0); }
        else if (k == '.') { q->p++; add(q, ANY, 0); }
        else if (k == '[') { q->p++; bracket(q); }
        else if (ere(q) ? k == '(' : k == '\\' && q->p[1] == '(') {
            int g = ++q->c->groups;
            if (q->depth == 200) { fail(q, REG_ESPACE); return; }
            q->p += ere(q) ? 1 : 2;
            add(q, SAVE, 2 * g);
            q->depth++;
            either(q);
            q->depth--;
            if (!q->error && !*q->p) { fail(q, REG_EPAREN); return; }
            q->p += ere(q) ? 1 : 2;
            add(q, SAVE, 2 * g + 1);
        } else if (k == '\\') {
            char c = q->p[1];
            struct set *s;
            if (!c) { fail(q, REG_EESCAPE); return; }
            q->p++;
            if (c == ')' && !ere(q)) { fail(q, REG_EPAREN); return; }
            if (c >= '1' && c <= '9') { fail(q, REG_ESUBREG); return; }
            if (c == 'b' || c == 'B') { q->p++; add(q, c == 'b' ? WORD_EDGE : NO_EDGE, 0); }
            else if (c == 'w' || c == 'W' || c == 's' || c == 'S') { q->p++; if ((s = new_set(q))) { s->not = c < 'a'; s->kinds = (c | 32) == 'w' ? ALNUM : SPACE; if ((c | 32) == 'w') range(q, s, '_', '_'); } }
            else add(q, CHAR, (int)letter(&q->p, NULL));
        } else add(q, CHAR, (int)letter(&q->p, NULL));
        if (!q->error) repeat(q, at);
    }
}
static void either(struct parser *q) {
    int at = q->c->n;
    row(q);
    while (!q->error && *q->p && *q->p == (ere(q) ? '|' : '\\') && (ere(q) || q->p[1] == '|')) {
        q->p += ere(q) ? 1 : 2;
        put(q, at, SPLIT, 1, q->c->n - at + 2);
        int jump = q->c->n;
        add(q, JUMP, 0);
        row(q);
        if (!q->error) q->c->s[jump].x = q->c->n - jump;
        /* a third one is an alternative to both */
    }
}
void regfree(regex_t *r) {
    struct code *c = r->re_code;
    if (!c) return;
    for (int i = 0; i < c->nsets; i++) free(c->sets[i].r);
    free(c->sets); free(c->s); free(c);
    r->re_code = NULL;
}
int regcomp(regex_t *r, const char *pattern, int flags) {
    struct parser q = {pattern, calloc(1, sizeof(struct code)), flags, 0, 0};
    *r = (regex_t){0, q.c, flags};
    if (!q.c) return REG_ESPACE;
    either(&q);
    if (!q.error && *q.p) fail(&q, REG_EPAREN);
    add(&q, MATCH, 0);
    r->re_nsub = (size_t)q.c->groups;
    if (q.error) regfree(r);
    return q.error;
}

/* ---- the text ---- */
static bool kind(u32 c, int i) { return c < 0x80000000u && iswctype((wint_t)c, (wctype_t)wctype(names[i])); }
static u32 other_case(u32 c) { if (c >= 0x80000000u) return c; u32 l = (u32)towlower((wint_t)c); return l != c ? l : (u32)towupper((wint_t)c); }
static bool in_set(const struct set *s, u32 c) {
    for (int i = 0; i < s->n; i++) if (c >= s->r[i][0] && c <= s->r[i][1]) return true;
    for (size_t i = 0; i < ARRAY_LEN(names); i++) if (s->kinds & 1 << i && kind(c, (int)i)) return true;
    return false;
}
static bool takes(const struct code *c, const struct step *s, u32 ch, int flags) {
    if (s->op == ANY) return ch != '\n' || !(flags & REG_NEWLINE);
    if (s->op == CHAR) return (u32)s->x == ch || (flags & REG_ICASE && (u32)s->x == other_case(ch));
    const struct set *t = &c->sets[s->x];
    return (in_set(t, ch) || (flags & REG_ICASE && in_set(t, other_case(ch)))) != t->not;
}
struct list { int n, *step; u32 *where; regoff_t *saved; }; /* the places in the program where it is at the moment, the preferred one first */
struct job { int step, slot; regoff_t old; };                /* step -1: the slot gets its old value back */
struct run { const struct code *c; const char *text, *end; int slots, flags, how; struct job *stack; regoff_t *now; };
static bool wordy(const struct run *r, const char *p) { return p >= r->text && p < r->end && (isalnum((u8)*p) || *p == '_' || *p < 0); }
static bool holds(const struct run *r, int op, const char *p) {
    bool lines = r->flags & REG_NEWLINE;
    if (op == BEGIN) return p == r->text ? !(r->how & REG_NOTBOL) : lines && p[-1] == '\n';
    if (op == END) return p == r->end ? !(r->how & REG_NOTEOL) : lines && *p == '\n';
    return (wordy(r, p - 1) != wordy(r, p)) == (op == WORD_EDGE);
}
static void follow(struct run *r, struct list *l, int step, const char *p) { /* to all steps that wait for a character */
    int n = 0;
    r->stack[n++] = (struct job){step, 0, 0};
    while (n) {
        struct job j = r->stack[--n];
        if (j.step < 0) { r->now[j.slot] = j.old; continue; }
        if (l->where[j.step] < (u32)l->n && l->step[l->where[j.step]] == j.step) continue; /* it is there already, and that one is preferred */
        const struct step *s = &r->c->s[j.step];
        l->where[j.step] = (u32)l->n;
        l->step[l->n] = j.step;
        if (r->slots) memcpy(l->saved + (size_t)l->n * (size_t)r->slots, r->now, (size_t)r->slots * sizeof *r->now);
        l->n++;
        if (s->op == JUMP) r->stack[n++] = (struct job){j.step + s->x, 0, 0};
        else if (s->op == SPLIT) { r->stack[n++] = (struct job){j.step + s->y, 0, 0}; r->stack[n++] = (struct job){j.step + s->x, 0, 0}; }
        else if (s->op == SAVE) {
            if (s->x < r->slots) { r->stack[n++] = (struct job){-1, s->x, r->now[s->x]}; r->now[s->x] = p - r->text; }
            r->stack[n++] = (struct job){j.step + 1, 0, 0};
        } else if (s->op >= BEGIN && s->op <= NO_EDGE && holds(r, s->op, p)) r->stack[n++] = (struct job){j.step + 1, 0, 0};
    }
}
int regexec(const regex_t *re, const char *text, size_t nm, regmatch_t *m, int how) {
    const struct code *c = re->re_code;
    if (!c) return REG_BADPAT;
    const char *from = text, *end = NULL;
    if (how & REG_STARTEND) { from = text + m[0].rm_so; end = text + m[0].rm_eo; } else end = text + strlen(text);
    if (re->re_flags & REG_NOSUB) nm = 0;
    size_t slots = nm ? 2 * MIN(nm, (size_t)c->groups + 1) : 0, n = (size_t)c->n, all = n * slots;
    struct run r = {c, from, end, (int)slots, re->re_flags, how, malloc((2 * n + 2) * sizeof(struct job) + (slots * 2 + 2) * sizeof(regoff_t)), NULL};
    char *mem = malloc(2 * (n * (sizeof(int) + sizeof(u32)) + all * sizeof(regoff_t)) + 16);
    if (!r.stack || !mem) { free(r.stack); free(mem); return REG_ESPACE; }
    r.now = (regoff_t *)(r.stack + 2 * n + 2);
    regoff_t *best = r.now + slots;
    struct list l[2], *a = &l[0], *b = &l[1];
    regoff_t *sv = (regoff_t *)mem;
    int *st = (int *)(sv + 2 * all);
    for (int i = 0; i < 2; i++) { l[i] = (struct list){0, st, (u32 *)(st + n), sv + (size_t)i * all}; st += 2 * n; }
    for (size_t i = 0; i < 2; i++) memset(l[i].where, 0xff, n * sizeof(u32));
    bool found = false;
    for (const char *p = from;;) {
        if (!found) { for (size_t i = 0; i < slots; i++) r.now[i] = -1; if (slots) r.now[0] = p - from; follow(&r, a, 0, p); } /* another one may begin here; those that began before come first */
        if (!a->n) break;
        const char *next = p;
        u32 ch = p < end ? letter(&next, end) : 0;
        b->n = 0;
        for (int i = 0; i < a->n; i++) {
            const struct step *s = &c->s[a->step[i]];
            regoff_t *mine = slots ? a->saved + (size_t)i * slots : NULL;
            if (found && mine[0] > best[0]) continue; /* begins later than the one that was found */
            if (s->op == MATCH) {
                if (!slots) { free(r.stack); free(mem); return 0; }
                if (!found || mine[0] < best[0] || p - from > best[1]) { memcpy(best, mine, slots * sizeof *best); best[1] = p - from; found = true; }
            } else if (s->op <= SET && p < end && takes(c, s, ch, re->re_flags)) {
                if (slots) memcpy(r.now, mine, slots * sizeof *mine);
                follow(&r, b, a->step[i] + 1, next);
            }
        }
        struct list *t = a; a = b; b = t;
        if (p >= end) break;
        p = next;
    }
    if (found) for (size_t i = 0; i < nm; i++) { bool there = 2 * i < slots && best[2 * i] >= 0 && best[2 * i + 1] >= 0; regoff_t o = from - text; m[i] = there ? (regmatch_t){best[2 * i] + o, best[2 * i + 1] + o} : (regmatch_t){-1, -1}; }
    free(r.stack); free(mem);
    return found ? 0 : REG_NOMATCH;
}
size_t regerror(int e, const regex_t *r, char *b, size_t size) {
    static const char *const text[] = {"No error", "No match", "This is not a regular expression", "Unknown character in [. .]", "Unknown class in [: :]", "\\ at the end", "\\1 to \\9 are not supported", "[ without ]", "( or ) without the other one",
        "{ without }", "Not a number of times", "The range ends before it begins", "Too large", "Nothing before *, +, ? or {"};
    const char *s = e >= 0 && e < (int)ARRAY_LEN(text) ? text[e] : "Unknown error";
    size_t n = strlen(s) + 1;
    (void)r;
    if (size) { size_t k = MIN(n, size) - 1; memcpy(b, s, k); b[k] = 0; }
    return n;
}