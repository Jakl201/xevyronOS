/* Name resolution and TCP convenience functions. The client for HTTP is in web/http.c. */
#include <xev.h>

void ip_str(char *o, u32 ip) { snprintf(o, 16, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255); }
bool ip_parse(const char *s, u32 *ip) {
    u32 v = 0;
    for (int i = 0; i < 4; i++) {
        char *e;
        if (!isdigit(*s)) return false;
        long n = strtol(s, &e, 10);
        if (n > 255 || *e != (i < 3 ? '.' : 0)) return false;
        v = v << 8 | (u32)n;
        s = e + 1;
    }
    *ip = v;
    return true;
}
/* A name in an answer: parts with their length in front, which may go on at another place. Only letters that can be printed are let through. */
static bool read_name(const u8 *r, size_t len, size_t at, char *out, size_t size) {
    size_t k = 0;
    for (int jumps = 0; at < len && r[at];) {
        size_t l = r[at++];
        if ((l & 0xC0) == 0xC0) { if (at >= len || ++jumps > 32) return false; at = (l & 63) << 8 | r[at]; continue; }
        if (l > 63 || at + l > len || k + l + 2 > size) return false;
        if (k) out[k++] = '.';
        for (; l; l--, at++) { if (r[at] <= ' ' || r[at] > '~') return false; out[k++] = (char)r[at]; }
    }
    out[k] = 0;
    return k && at < len;
}
/* Asks the name server. TYPE_A: out is a u32; TYPE_PTR: a name */
enum { TYPE_A = 1, TYPE_PTR = 12 };
static int ask(const char *host, u8 kind, void *out, size_t size) {
    struct netinfo ni;
    int e = (int)SC(netinfo, &ni);
    if (e) return e;
    if (!ni.dns) return -ENETUNREACH;
    u8 q[300] = {0}, r[1500];
    u16 id;
    SC(random, &id, 2);
    q[0] = (u8)(id >> 8); q[1] = (u8)id; q[2] = 1; q[5] = 1;
    size_t n = 12;
    if (strlen(host) > 250) return -ENAMETOOLONG;
    for (const char *p = host; *p;) {
        size_t l = 0;
        while (p[l] && p[l] != '.') l++;
        if (!l || l > 63) return -EINVAL;
        q[n++] = (u8)l;
        memcpy(q + n, p, l);
        n += l;
        p += l + (p[l] == '.');
    }
    q[n++] = 0; q[n++] = 0; q[n++] = kind; q[n++] = 0; q[n++] = 1; /* class IN */
    int fd = (int)SC(socket, SOCK_DGRAM);
    if (fd < 0) return fd;
    struct sockaddr a = {ni.dns, 53, 0}, from;
    e = -ETIMEDOUT;
    SC(connect, fd, &a);
    for (int tries = 0; tries < 4 && e == -ETIMEDOUT; tries++) {
        ssize_t sent = sendto(fd, q, n, &a);
        if (sent < 0 && sent != -EAGAIN) { e = (int)sent; break; }
        ssize_t len = recvfrom(fd, r, sizeof r, &from, 1500);
        if (len < 12 || r[0] != q[0] || r[1] != q[1]) { if (len < 0 && len != -ETIMEDOUT) e = (int)len; continue; }
        e = -ENOENT;
        int answers = r[6] << 8 | r[7];
        size_t o = n;
        while (answers-- > 0 && o + 12 <= (size_t)len) {
            while (o < (size_t)len && r[o] && (r[o] & 0xC0) != 0xC0) o += r[o] + 1u;
            o += o < (size_t)len && r[o] ? 2 : 1;
            if (o + 10 > (size_t)len) break;
            u16 type = (u16)(r[o] << 8 | r[o + 1]), dl = (u16)(r[o + 8] << 8 | r[o + 9]);
            o += 10;
            if (type == TYPE_A && kind == type && dl == 4 && o + 4 <= (size_t)len) { *(u32 *)out = IP4(r[o], r[o + 1], r[o + 2], r[o + 3]); e = 0; break; }
            if (type == TYPE_PTR && kind == type && read_name(r, (size_t)len, o, out, size)) { e = 0; break; }
            o += dl;
        }
    }
    close(fd);
    return e;
}
int net_resolve(const char *host, u32 *ip) {
    char own[256];
    if (ip_parse(host, ip)) return 0;
    if (!config_get("hostname", own, sizeof own)) strlcpy(own, "xevyron", sizeof own);
    if (!strcasecmp(host, "localhost") || !strcasecmp(host, own)) { *ip = IP4(127, 0, 0, 1); return 0; }
    return ask(host, TYPE_A, ip, sizeof *ip);
}
int net_name(u32 ip, char *out, size_t n) {
    char q[40];
    if (ip == IP4(127, 0, 0, 1)) return strlcpy(out, "localhost", n) < n ? 0 : -ENAMETOOLONG;
    snprintf(q, sizeof q, "%u.%u.%u.%u.in-addr.arpa", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24);
    return ask(q, TYPE_PTR, out, n);
}
int tcp_connect(const char *host, u16 port) {
    struct sockaddr a = {0, port, 0};
    int e = net_resolve(host, &a.ip);
    if (e) return e;
    int fd = (int)SC(socket, SOCK_STREAM);
    if (fd < 0) return fd;
    if ((e = (int)SC(connect, fd, &a))) { close(fd); return e; }
    return fd;
}
