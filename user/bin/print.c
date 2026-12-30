/* print: Print on a printer of the network.
 *   print                      lists the printers
 *   print [-p PRINTER] [-n COPIES] [-2] [-g] [-m PAPER] FILE     a PDF, a JPEG, PWG raster or a text; - = standard input; -2: both sides, -g: without color, -2s: both sides, turned over the short edge
 *   print -t                   the list for programs: name, address, what it can do, separated by tabs; with -p the printer itself is asked, and its papers follow
 * PRINTER is a name from the list, a part of it, or an address like ipp://192.168.1.20/ipp/print.
 *
 * Printers say in the network what they are called and what they can do (DNS-SD over multicast DNS). They are asked from a port of our own, so they answer
 * to us alone. Then they speak IPP over HTTP, as for AirPrint and IPP Everywhere, and need no driver: they take whole documents. Nothing here trusts what
 * comes from the network: every length is checked, and names are only shown after control characters have been taken out. */
#include <xev.h>

#define MDNS_IP IP4(224, 0, 0, 251)
#define MAXP 32
enum { T_A = 1, T_PTR = 12, T_TXT = 16, T_SRV = 33 };
enum { F_PDF = 1, F_JPEG = 2, F_PWG = 4, F_COLOR = 8, F_DUPLEX = 16 };
struct printer {
    char name[64];              /* the first part of its name, as people read it */
    char host[128], path[128];
    u32 ip;
    u16 port;
    u32 can;                    /* F_ */
    bool srv, txt;
};
static char papers[4096];           /* of the printer that was asked last, with spaces between them; the usual one first */
static struct printer list[MAXP];
static int count;
static const char SERVICE[] = "_ipp._tcp.local";

/* ---- names and records of DNS ---- */
struct packet { const u8 *b; size_t n; };
/* A name as text; the first part may contain anything, so dots and backslashes in it get a backslash. -> where it ends, 0 for a mistake */
static size_t name_at(struct packet m, size_t at, char *out, size_t size) {
    size_t k = 0, end = 0;
    for (int jumps = 0;;) {
        if (at >= m.n) return 0;
        size_t l = m.b[at++];
        if ((l & 0xC0) == 0xC0) {
            if (at >= m.n || ++jumps > 32) return 0;
            if (!end) end = at + 1;
            at = (l & 63) << 8 | m.b[at];
            continue;
        }
        if (l > 63 || at + l > m.n) return 0;
        if (!l) break;
        if (k && k + 1 < size) out[k++] = '.';
        for (; l; l--, at++) {
            if ((m.b[at] == '.' || m.b[at] == '\\') && k + 2 < size) out[k++] = '\\';
            if (k + 1 >= size) return 0;
            out[k++] = (char)m.b[at];
        }
    }
    out[k] = 0;
    return end ? end : at;
}
static size_t put_name(u8 *q, size_t n, size_t cap, const char *s) {
    while (*s) {
        size_t at = n++, l = 0;
        for (; *s && *s != '.'; s++) {
            if (*s == '\\' && s[1]) s++;
            if (n >= cap || ++l > 63) return 0;
            q[n++] = (u8)*s;
        }
        if (*s) s++;
        if (at >= cap || !l) return 0;
        q[at] = (u8)l;
    }
    if (n >= cap) return 0;
    q[n++] = 0;
    return n;
}
static void question(int fd, const char *name, u16 type) {
    u8 q[400] = {0};
    struct sockaddr to = {MDNS_IP, 5353, 0};
    q[5] = 1;
    size_t n = put_name(q, 12, sizeof q - 4, name);
    if (!n) return;
    q[n++] = 0; q[n++] = (u8)type; q[n++] = 0x80; q[n++] = 1; /* class IN; the answer may come to us alone */
    sendto(fd, q, n, &to);
}
static bool clean(char *o, const char *s, size_t n) { /* for people, and for lists that are separated by tabs: no control characters, and only whole letters */
    size_t k = 0;
    for (; *s && *s != '.'; s++) {
        if (*s == '\\' && s[1]) s++;
        if (k + 1 >= n) break;
        o[k++] = (u8)*s < ' ' || *s == 127 ? ' ' : *s;
    }
    if (k + 1 >= n) while (k && ((u8)o[k - 1] & 0xC0) == 0x80) k--;
    o[k] = 0;
    return k;
}
static struct printer *of(const char *full, bool make) {
    char name[64];
    size_t l = strlen(full), s = sizeof SERVICE;
    if (l <= s || strcasecmp(full + l - s + 1, SERVICE) || full[l - s] != '.' || !clean(name, full, sizeof name)) return NULL;
    for (int i = 0; i < count; i++) if (!strcmp(list[i].name, name)) return &list[i];
    if (!make || count == MAXP) return NULL;
    struct printer *p = &list[count++];
    *p = (struct printer){.port = 631};
    strlcpy(p->name, name, sizeof p->name);
    return p;
}
static bool like(const char *s, const char *part) { size_t n = strlen(part); for (; *s; s++) if (!strncasecmp(s, part, n)) return true; return false; }
static bool has(const char *l, const char *w) { /* one of the words between commas */
    for (size_t n = strlen(w); l; l = strchr(l, ',')) { if (*l == ',') l++; if (!strncasecmp(l, w, n) && (!l[n] || l[n] == ',')) return true; }
    return false;
}
static void text_record(struct printer *p, const u8 *b, size_t n) {
    p->txt = true;
    for (size_t at = 0; at < n;) {
        size_t l = b[at++];
        char s[256];
        if (at + l > n) return;
        memcpy(s, b + at, l);
        s[l] = 0;
        at += l;
        if (!strncasecmp(s, "rp=", 3)) { const char *r = s + 3; while (*r == '/') r++; snprintf(p->path, sizeof p->path, "/%s", r); }
        if (!strncasecmp(s, "pdl=", 4)) p->can |= (has(s + 4, "application/pdf") ? F_PDF : 0) | (has(s + 4, "image/jpeg") ? F_JPEG : 0) | (has(s + 4, "image/pwg-raster") ? F_PWG : 0);
        if (!strcasecmp(s, "Color=T")) p->can |= F_COLOR;
        if (!strcasecmp(s, "Duplex=T")) p->can |= F_DUPLEX;
    }
    for (char *c = p->path; *c; c++) if (*c <= ' ' || *c > '~') *c = '_';
}
static void answer(struct packet m, u32 from) {
    static char full[1100], other[1100];
    if (m.n < 12 || !(m.b[2] & 0x80)) return;
    size_t at = 12;
    for (int i = m.b[4] << 8 | m.b[5]; i > 0; i--) { at = name_at(m, at, full, sizeof full); if (!at) return; at += 4; }
    int all = (m.b[6] << 8 | m.b[7]) + (m.b[8] << 8 | m.b[9]) + (m.b[10] << 8 | m.b[11]);
    for (; all > 0; all--) {
        at = name_at(m, at, full, sizeof full);
        if (!at || at + 10 > m.n) return;
        int type = m.b[at] << 8 | m.b[at + 1];
        size_t l = (size_t)(m.b[at + 8] << 8 | m.b[at + 9]);
        at += 10;
        if (at + l > m.n) return;
        const u8 *d = m.b + at;
        struct printer *p;
        if (type == T_PTR && !strcasecmp(full, SERVICE) && name_at(m, at, other, sizeof other)) of(other, true);
        if (type == T_SRV && l > 6 && (p = of(full, true)) && name_at(m, at + 6, other, sizeof other)) {
            p->srv = true;
            p->port = (u16)(d[4] << 8 | d[5]);
            strlcpy(p->host, other, sizeof p->host);
            for (char *c = p->host; *c; c++) if (*c <= ' ' || *c > '~') *c = '_';
            if (!p->ip) p->ip = from; /* until its address is told: whoever answers for it */
        }
        if (type == T_TXT && (p = of(full, true))) text_record(p, d, l);
        if (type == T_A && l == 4) for (int i = 0; i < count; i++) if (!strcasecmp(list[i].host, full)) list[i].ip = IP4(d[0], d[1], d[2], d[3]);
        at += l;
    }
}
static int by_name(const void *a, const void *b) { return strcasecmp(((const struct printer *)a)->name, ((const struct printer *)b)->name); }
static int find_all(const char *enough) { /* stops as soon as this one is known */
    static u8 b[9000];
    struct netinfo ni;
    int fd = (int)SC(socket, SOCK_DGRAM);
    if (fd < 0) return fd;
    if (SC(netinfo, &ni) || !ni.configured) { close(fd); return -ENETDOWN; }
    SC(sockctl, fd, SOCK_SETIP, 1u << 24 | 255u << 16 | 64);
    u64 start = clock_ms();
    int asked = 0;
    static const int when[] = {0, 250, 900, 2000};
    for (u64 t; (t = clock_ms() - start) < 2600;) {
        if (asked < 4 && t >= (u64)when[asked]) {
            question(fd, SERVICE, T_PTR);
            for (int i = 0; i < count && asked; i++) if (!list[i].srv || !list[i].txt) {
                char full[300];
                size_t k = 0;
                for (const char *s = list[i].name; *s && k < 200; s++) { if (*s == '.' || *s == '\\') full[k++] = '\\'; full[k++] = *s; }
                snprintf(full + k, sizeof full - k, ".%s", SERVICE);
                if (!list[i].srv) question(fd, full, T_SRV);
                if (!list[i].txt) question(fd, full, T_TXT);
            }
            asked++;
        }
        struct sockaddr from;
        ssize_t n = recvfrom(fd, b, sizeof b, &from, asked < 4 ? MAX(1, (i64)when[asked] - (i64)t) : 100);
        if (n > 0 && from.port == 5353) answer((struct packet){b, (size_t)n}, from.ip);
        bool all = true;
        for (int i = 0; i < count; i++) if (!list[i].srv || !list[i].txt) all = false;
        if (all && !enough && clock_ms() - start > 1400) break; /* they answer within a second, or not at all */
        if (enough) for (int i = 0; i < count; i++) if (!strcmp(list[i].name, enough) && list[i].srv && list[i].txt) { list[0] = list[i]; count = 1; close(fd); return 0; }
    }
    close(fd);
    for (int i = 0; i < count; i++) if (!list[i].srv || !list[i].ip) list[i--] = list[--count]; /* it does not say where it is */
    sort(list, (size_t)count, sizeof *list, by_name);
    return 0;
}

/* ---- IPP ---- */
struct buf { u8 *b; size_t n, cap; };
static void put(struct buf *o, const void *d, size_t n) {
    if (o->n + n > o->cap) { o->cap = (o->n + n) * 2 + 256; if (!(o->b = realloc(o->b, o->cap))) die("print: not enough memory"); }
    memcpy(o->b + o->n, d, n);
    o->n += n;
}
static void put16(struct buf *o, size_t v) { put(o, (u8[]){(u8)(v >> 8), (u8)v}, 2); }
static void attr(struct buf *o, int tag, const char *name, const char *value) { put(o, (u8[]){(u8)tag}, 1); put16(o, strlen(name)); put(o, name, strlen(name)); put16(o, strlen(value)); put(o, value, strlen(value)); }
static void number(struct buf *o, const char *name, u32 v) { put(o, (u8[]){0x21}, 1); put16(o, strlen(name)); put(o, name, strlen(name)); put16(o, 4); put16(o, v >> 16); put16(o, v & 0xFFFF); }
static struct buf request(const struct printer *p, int op) {
    struct buf o = {0};
    char uri[300], ip[16];
    ip_str(ip, p->ip);
    snprintf(uri, sizeof uri, "ipp://%s:%u%s", *p->host ? p->host : ip, p->port, p->path);
    put(&o, (u8[]){2, 0, (u8)(op >> 8), (u8)op, 0, 0, 0, 1, 1}, 9); /* version 2.0, the first request, attributes of the operation */
    attr(&o, 0x47, "attributes-charset", "utf-8");
    attr(&o, 0x48, "attributes-natural-language", "en");
    attr(&o, 0x45, "printer-uri", uri);
    return o;
}
/* Sends it over HTTP. -> the answer of the printer without the head of HTTP, NULL after a message */
static u8 *talk(const struct printer *p, const struct buf *ask, const u8 *doc, size_t size, size_t *len) {
    char head[700], ip[16];
    ip_str(ip, p->ip);
    int fd = tcp_connect(ip, p->port);
    if (fd < 0) { fdprintf(2, "print: %s does not answer: %s\n", p->name, strerror(fd)); return NULL; }
    SC(sockctl, fd, SOCK_SETWAITS, 60000ull << 32 | 60000); /* a printer may have to wake up first */
    int n = snprintf(head, sizeof head, "POST %s HTTP/1.1\r\nHost: %s:%u\r\nUser-Agent: Xevyron\r\nContent-Type: application/ipp\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n", p->path, *p->host ? p->host : ip, p->port, ask->n + size);
    struct { const void *b; size_t n; } part[3] = {{head, (size_t)n}, {ask->b, ask->n}, {doc, size}};
    for (int i = 0; i < 3; i++) for (size_t at = 0; at < part[i].n;) {
        ssize_t w = write(fd, (const u8 *)part[i].b + at, MIN(part[i].n - at, 65536ul));
        if (w <= 0) { i = 3; break; } /* it may have answered already that it does not want it */
        at += (size_t)w;
    }
    struct buf in = {0};
    u8 b[4096];
    ssize_t r;
    while ((r = read(fd, b, sizeof b)) > 0 && in.n < 1 << 20) put(&in, b, (size_t)r);
    close(fd);
    put(&in, "", 1);
    u8 *t = in.b, *end = in.b + in.n - 1, *body = NULL;
    int status = 0;
    while (t < end) { /* "100 Continue" may come first */
        char *e = strstr((char *)t, "\r\n\r\n");
        if (!e || strncmp((char *)t, "HTTP/1.", 7)) break;
        status = atoi((char *)t + 9);
        *e = 0;
        body = (u8 *)e + 4;
        if (status / 100 != 1) break;
        t = body;
        body = NULL;
    }
    if (!body || status != 200) { fdprintf(2, status ? "print: %s refuses (HTTP %d)\n" : "print: %s gives no answer\n", p->name, status); free(in.b); return NULL; }
    bool chunks = false;
    for (char *l = (char *)t; (l = strstr(l, "\r\n")); ) { l += 2; if (!strncasecmp(l, "transfer-encoding:", 18) && strstr(l, "chunked")) chunks = true; }
    size_t k = 0;
    if (chunks) for (u8 *c = body; c < end;) {
        char *e;
        long given = strtol((char *)c, &e, 16);
        size_t l = given > 0 ? (size_t)given : 0;
        char *nl = strstr(e, "\r\n");
        if (!l || !nl || l > (size_t)(end - (u8 *)nl) - 2) break;
        memmove(in.b + k, nl + 2, l);
        k += l;
        c = (u8 *)nl + 2 + l + 2;
    } else { k = (size_t)(end - body); memmove(in.b, body, k); }
    in.b[k] = 0;
    *len = k;
    return in.b;
}
/* Goes through the attributes of an answer. at: 8 in the beginning. -> false at the end */
struct value { int tag; char name[64]; const u8 *v; size_t n; };
static bool next(const u8 *b, size_t len, size_t *at, struct value *o) {
    while (*at < len) {
        int tag = b[(*at)++];
        if (tag == 3) return false;
        if (tag < 16) continue; /* another group begins */
        if (*at + 2 > len) return false;
        size_t l = (size_t)(b[*at] << 8 | b[*at + 1]);
        *at += 2;
        if (*at + l + 2 > len) return false;
        if (l) { size_t k = MIN(l, sizeof o->name - 1); memcpy(o->name, b + *at, k); o->name[k] = 0; } /* without a name: one more value of the same */
        *at += l;
        o->n = (size_t)(b[*at] << 8 | b[*at + 1]);
        *at += 2;
        if (*at + o->n > len) return false;
        o->v = b + *at;
        o->tag = tag;
        *at += o->n;
        return true;
    }
    return false;
}
static bool is(const struct value *v, const char *name, const char *text) { return !strcmp(v->name, name) && v->n == strlen(text) && !memcmp(v->v, text, v->n); }
static u32 num(const struct value *v) { return v->n == 4 ? (u32)v->v[0] << 24 | (u32)v->v[1] << 16 | (u32)v->v[2] << 8 | v->v[3] : 0; }
static const char *why(int s) {
    switch (s) {
    case 0x401: case 0x402: case 0x403: return "it wants to know who prints, which is not possible yet";
    case 0x406: return "it does not know that way";
    case 0x408: return "the document is too large for it";
    case 0x40A: return "it cannot read this kind of document";
    case 0x40B: return "it cannot do one of the things that were asked for";
    case 0x411: return "the document is damaged";
    case 0x500: case 0x504: return "it has an error";
    case 0x502: return "it is out of order at the moment";
    case 0x503: case 0x507: return "it is busy, try it again later";
    case 0x506: return "it accepts no documents at the moment";
    default: return "it does not say more";
    }
}
static int status_of(const u8 *b, size_t n) { return n < 9 ? 0xFFFF : b[2] << 8 | b[3]; }
static bool ask_what(struct printer *p) { /* what it says itself counts more than what it told the network */
    static const char *const want[] = {"document-format-supported", "color-supported", "sides-supported", "media-default", "media-supported"};
    struct buf o = request(p, 0x000B);
    for (size_t i = 0; i < sizeof want / sizeof *want; i++) attr(&o, 0x44, i ? "" : "requested-attributes", want[i]);
    put(&o, (u8[]){3}, 1);
    size_t n, at = 8;
    u8 *b = talk(p, &o, NULL, 0, &n);
    free(o.b);
    if (!b) return false;
    int s = status_of(b, n);
    if (s >= 0x100) { fdprintf(2, "print: %s: %s (%04x)\n", p->name, s == 0xFFFF ? "this is no printer that speaks IPP" : why(s), s); free(b); return false; }
    struct value v = {0};
    u32 can = 0;
    size_t k = 0;
    *papers = 0;
    for (int usual = 1; usual >= 0; usual--, at = 8, v = (struct value){0}) while (next(b, n, &at, &v)) if (!strcmp(v.name, usual ? "media-default" : "media-supported") && v.tag >= 0x41 && v.tag <= 0x44 && v.n && v.n < 128 && k + v.n + 2 < sizeof papers) {
        bool fine = true;
        for (size_t i = 0; i < v.n; i++) if (v.v[i] <= ' ' || v.v[i] > '~') fine = false;
        if (!fine) continue;
        if (k) papers[k++] = ' ';
        memcpy(papers + k, v.v, v.n);
        papers[k += v.n] = 0;
    }
    while (next(b, n, &at, &v)) {
        if (is(&v, "document-format-supported", "application/pdf")) can |= F_PDF;
        if (is(&v, "document-format-supported", "image/jpeg")) can |= F_JPEG;
        if (is(&v, "document-format-supported", "image/pwg-raster")) can |= F_PWG;
        if (!strcmp(v.name, "color-supported") && v.n == 1 && *v.v) can |= F_COLOR;
        if (is(&v, "sides-supported", "two-sided-long-edge")) can |= F_DUPLEX;
    }
    p->can = can;
    free(b);
    return true;
}

/* ---- a text becomes a PDF: Courier with 10 points on A4, 66 lines of 80 letters ---- */
static struct buf from_text(const u8 *t, size_t n, int *lost) {
    struct buf o = {0};
    size_t *at = NULL, nat = 0, room = 0;
    char s[200];
    enum { LINES = 66, COLS = 80 };
#define OBJ() do { if (nat == room) { room = room * 2 + 64; if (!(at = realloc(at, room * sizeof *at))) die("print: not enough memory"); } at[nat++] = o.n; put(&o, s, (size_t)snprintf(s, sizeof s, "%lu 0 obj", nat)); } while (0)
#define SAY(...) put(&o, s, (size_t)snprintf(s, sizeof s, __VA_ARGS__))
    SAY("%%PDF-1.4\n");
    OBJ(); SAY("<</Type/Catalog/Pages 2 0 R>>endobj\n");
    size_t pages_at = nat++; /* written at the end, when all are known */
    if (nat > room) die("print: not enough memory");
    OBJ(); SAY("<</Type/Font/Subtype/Type1/BaseFont/Courier/Encoding/WinAnsiEncoding>>endobj\n");
    size_t first = nat;
    for (size_t i = 0; i < n || nat == first;) {
        struct buf page = {0};
        put(&page, "BT /F 10 Tf 12 TL 57 785 Td\n", 28);
        bool over = false;
        for (int line = 0; line < LINES && i < n && !over; line++) {
            put(&page, "(", 1);
            for (int col = 0; i < n; ) {
                u32 c = t[i];
                int more = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : 0;
                if (c == '\n') { i++; break; }
                if (c == 12) { i++; over = true; break; }
                if (c == '\r') { i++; continue; }
                if (c == '\t') { do put(&page, " ", 1); while (++col % 8 && col < COLS); i++; if (col >= COLS) break; continue; }
                if (col == COLS) break;
                if (more && i + (size_t)more < n) { c &= 0x3Fu >> more; for (int k = 1; k <= more; k++) c = c << 6 | (t[i + (size_t)k] & 63); i += (size_t)more; }
                i++;
                static const u16 win[] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
                if (c > 0xFF || (c >= 0x80 && c < 0xA0)) { u32 w = 0; for (u32 k = 0; k < sizeof win / sizeof *win; k++) if (win[k] == c) w = 0x80 + k; c = w; }
                if (c < ' ' || c == 127) { c = '?'; ++*lost; }
                if (c == '(' || c == ')' || c == '\\') put(&page, "\\", 1);
                put(&page, (u8[]){(u8)c}, 1);
                col++;
            }
            put(&page, ") Tj T*\n", 8);
        }
        put(&page, "ET", 2);
        OBJ(); SAY("<</Type/Page/Parent 2 0 R/MediaBox[0 0 595 842]/Resources<</Font<</F 3 0 R>>>>/Contents %lu 0 R>>endobj\n", nat + 1);
        OBJ(); SAY("<</Length %lu>>stream\n", page.n);
        put(&o, page.b, page.n);
        SAY("\nendstream endobj\n");
        free(page.b);
    }
    at[pages_at] = o.n;
    SAY("2 0 obj<</Type/Pages/Count %lu/Kids[", (nat - first) / 2);
    for (size_t i = first; i < nat; i += 2) SAY("%lu 0 R ", i + 1);
    SAY("]>>endobj\n");
    size_t x = o.n;
    SAY("xref\n0 %lu\n0000000000 65535 f \n", nat + 1);
    for (size_t i = 0; i < nat; i++) SAY("%010lu 00000 n \n", at[i]);
    SAY("trailer<</Size %lu/Root 1 0 R>>\nstartxref\n%lu\n%%%%EOF\n", nat + 1, x);
    free(at);
    return o;
}

static bool by_address(struct printer *p, const char *s) {
    char host[128];
    if (strncmp(s, "ipp://", 6)) return false;
    s += 6;
    size_t l = strcspn(s, ":/");
    if (!l || l >= sizeof host) die("print: %s is no address", s);
    memcpy(host, s, l);
    host[l] = 0;
    s += l;
    *p = (struct printer){.port = 631, .srv = true};
    if (*s == ':') { char *e; long n = strtol(s + 1, &e, 10); if (n < 1 || n > 65535) die("print: no port has the number %ld", n); p->port = (u16)n; s = e; }
    strlcpy(p->path, *s == '/' ? s : "/ipp/print", sizeof p->path);
    strlcpy(p->host, host, sizeof p->host);
    strlcpy(p->name, host, sizeof p->name);
    int e = net_resolve(host, &p->ip);
    if (e) die("print: %s: %s", host, e == -ENOENT ? "nobody has this name" : strerror(e));
    return true;
}
static u8 *read_all(int fd, size_t *n) {
    struct buf o = {0};
    static u8 b[65536];
    ssize_t r;
    while ((r = read(fd, b, sizeof b)) > 0) { put(&o, b, (size_t)r); if (o.n > 1u << 30) die("print: the document is too large"); }
    if (r < 0) die("print: %s", strerror((int)r));
    put(&o, "", 1);
    *n = o.n - 1;
    return o.b;
}
static struct printer *choose(const char *want) {
    struct printer *p = NULL;
    if (!count) die("print: no printer answers in this network");
    if (!want && count > 1) die("print: there are %d printers; which one? print -p NAME ...", count);
    if (!want) return &list[0];
    for (int i = 0; i < count; i++) if (!strcmp(list[i].name, want)) return &list[i];
    for (int i = 0; i < count; i++) if (like(list[i].name, want)) { if (p) die("print: more than one printer is called like %s", want); p = &list[i]; }
    if (!p) die("print: no printer is called %s", want);
    return p;
}
int main(int argc, char **argv) {
    const char *want = NULL, *file = NULL, *title = NULL;
    const char *paper = NULL;
    int copies = 1;
    bool both = false, edge = false, gray = false, tabs = false;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-p") && i + 1 < argc) want = argv[++i];
        else if (!strcmp(a, "-j") && i + 1 < argc) title = argv[++i];
        else if (!strcmp(a, "-n") && i + 1 < argc) copies = atoi(argv[++i]);
        else if (!strcmp(a, "-m") && i + 1 < argc) paper = argv[++i];
        else if (!strcmp(a, "-2")) both = true;
        else if (!strcmp(a, "-2s")) both = edge = true;
        else if (!strcmp(a, "-g")) gray = true;
        else if (!strcmp(a, "-t")) tabs = true;
        else if ((*a != '-' || !a[1]) && !file) file = a;
        else die("usage: print [-p PRINTER] [-n COPIES] [-2] [-g] [-m PAPER] [-j TITLE] FILE\n       print       lists the printers of the network");
    }
    if (copies < 1 || copies > 999) die("print: 1 to 999 copies");
    struct printer one, *p = NULL;
    if (want && by_address(&one, want)) p = &one;
    else {
        int e = find_all(want);
        if (e) die("print: %s", e == -ENETDOWN ? "there is no network connection" : strerror(e));
    }
    if (!file) {
        char ip[16];
        if (want) { if (!p) p = choose(want); if (!ask_what(p)) return 1; one = *p; p = &list[0]; *p = one; count = 1; }
        if (!count && !tabs) die("print: no printer answers in this network");
        for (int i = 0; i < count; i++) {
            struct printer *q = &list[i];
            ip_str(ip, q->ip);
            if (tabs) printf("%s\tipp://%s:%u%s\t%s%s%s%s%s%s%s\n", q->name, ip, q->port, q->path, q->can & F_PDF ? "pdf " : "", q->can & F_JPEG ? "jpeg " : "", q->can & F_PWG ? "pwg " : "", q->can & F_COLOR ? "color " : "", q->can & F_DUPLEX ? "duplex " : "", p ? "\t" : "", p ? papers : "");
            else printf("%-32s %-15s %s%s%s\n", q->name, ip, q->can & F_COLOR ? "color, " : "", q->can & F_DUPLEX ? "both sides, " : "", q->can & F_PDF ? "PDF" : q->can & F_JPEG ? "JPEG only" : "pictures only");
        }
        return 0;
    }
    if (!p) p = choose(want);
    size_t n;
    int fd = strcmp(file, "-") ? open(file, O_RDONLY) : 0;
    if (fd < 0) die("print: %s: %s", file, strerror(fd));
    u8 *doc = read_all(fd, &n);
    if (!n) die("print: %s is empty", file);
    if (!ask_what(p)) return 1;
    u32 kind = n > 4 && !memcmp(doc, "%PDF", 4) ? F_PDF : n > 3 && !memcmp(doc, "\xFF\xD8\xFF", 3) ? F_JPEG : n > 4 && !memcmp(doc, "RaS2", 4) ? F_PWG : 0;
    if (!kind) {
        int lost = 0;
        if (memchr(doc, 0, n)) die("print: %s is no PDF, no JPEG and no text", file);
        struct buf o = from_text(doc, n, &lost);
        if (lost) fdprintf(2, "print: %d of its letters %s not in the typeface and become ?\n", lost, lost == 1 ? "is" : "are");
        doc = o.b;
        n = o.n;
        kind = F_PDF;
    }
    if (!(p->can & kind)) die("print: %s does not take %s", p->name, kind == F_PDF ? "PDF files" : kind == F_JPEG ? "JPEG files" : "PWG raster");
    if (both && !(p->can & F_DUPLEX)) die("print: %s prints on one side only", p->name);
    struct buf o = request(p, 0x0002);
    char user[64] = "user";
    const char *u = getenv("USER");
    if (u && *u) strlcpy(user, u, sizeof user);
    attr(&o, 0x42, "requesting-user-name", user);
    char name[200];
    strlcpy(name, title ? title : strcmp(file, "-") ? path_base(file) : "Document", sizeof name);
    if (strlen(name) == sizeof name - 1) { size_t k = strlen(name); while (k && ((u8)name[k - 1] & 0xC0) == 0x80) k--; name[k ? k - 1 : 0] = 0; }
    attr(&o, 0x42, "job-name", name);
    attr(&o, 0x49, "document-format", kind == F_PDF ? "application/pdf" : kind == F_JPEG ? "image/jpeg" : "image/pwg-raster");
    put(&o, (u8[]){2}, 1); /* attributes of the job */
    if (copies > 1) number(&o, "copies", (u32)copies);
    if (p->can & F_DUPLEX) attr(&o, 0x44, "sides", edge ? "two-sided-short-edge" : both ? "two-sided-long-edge" : "one-sided");
    if (paper) attr(&o, 0x44, "media", paper);
    if (gray && p->can & F_COLOR) attr(&o, 0x44, "print-color-mode", "monochrome");
    put(&o, (u8[]){3}, 1);
    size_t len, at = 8;
    u8 *b = talk(p, &o, doc, n, &len);
    if (!b) return 1;
    int s = status_of(b, len);
    if (s >= 0x100) die("print: %s: %s (%04x)", p->name, why(s), s);
    struct value v = {0};
    u32 id = 0;
    while (next(b, len, &at, &v)) if (!strcmp(v.name, "job-id")) id = num(&v);
    printf("%s has accepted the document, number %u\n", p->name, id);
    return 0;
}
