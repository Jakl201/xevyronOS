/* <regex.h>: what tools/test_developer.py has worked out with Python for random patterns and texts, and by hand what differs between POSIX and others.
 *   patterns FILE       each line: flags, pattern, text, begin and end of the match (-1 -1: none), with tabs between them */
#include <errno.h>
#include <grp.h>
#include <net/if.h>
#include <pwd.h>
#include <regex.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
static int checks, failed;
static void check(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; printf("patterns.c:%d: %s\n", line, what); } }
#define CHECK(x) check(x, #x, __LINE__)
static int error_of(const char *p, int flags) { regex_t r; int e = regcomp(&r, p, flags); if (!e) regfree(&r); return e; }
/* the parts of the match, as "0-3 1-2"; "-" for a part without one; "no" */
static const char *parts(const char *p, int flags, const char *text, int how) {
    static char b[200]; regex_t r; regmatch_t m[5]; size_t at = 0; int e = regcomp(&r, p, flags);
    if (e) return "bad"; e = regexec(&r, text, 5, m, how); if (e) { regfree(&r); return e == REG_NOMATCH ? "no" : "error"; }
    b[0] = 0; for (size_t i = 0; i <= r.re_nsub && i < 5; i++) at += (size_t)(m[i].rm_so < 0 ? snprintf(b + at, sizeof b - at, " -") : snprintf(b + at, sizeof b - at, " %ld-%ld", (long)m[i].rm_so, (long)m[i].rm_eo));
    regfree(&r); return b + 1;
}
#define IS(p, f, t, w) check(!strcmp(parts(p, f, t, 0), w), p " in " t ": not " w, __LINE__)
static void times(void) { /* strptime: known texts, then what strftime has written for 20000 moments */
    struct tm t, u; char b[120], *e; static const char *const forms[] = {"%Y-%m-%d %H:%M:%S", "%c", "%D %I:%M:%S %p", "%d %b %Y %T", "%A, %d. %B %y %R:%S", "%Y %j %H%M%S", "%F %r", "%s"};
#define READ(s, f) (memset(&t, 0, sizeof t), e = strptime(s, f, &t))
    CHECK(READ("Sat, 26 Dec 2026 12:34:56 GMT rest", "%a, %d %b %Y %T GMT") && !strcmp(e, " rest") && t.tm_year == 126 && t.tm_mon == 11 && t.tm_mday == 26 && t.tm_hour == 12 && t.tm_min == 34 && t.tm_sec == 56 && t.tm_wday == 6 && t.tm_yday == 359);
    CHECK(READ("12 am", "%I %p") && t.tm_hour == 0); CHECK(READ("12 PM", "%I %p") && t.tm_hour == 12); CHECK(READ("pm 7", "%p %I") && t.tm_hour == 19); CHECK(READ("68", "%y") && t.tm_year == 168); CHECK(READ("69", "%y") && t.tm_year == 69); CHECK(READ("19 07", "%C %y") && t.tm_year == 7);
    CHECK(READ("+0530", "%z") && t.tm_gmtoff == 19800); CHECK(READ("-08:00x", "%z") && t.tm_gmtoff == -28800 && *e == 'x'); CHECK(READ("Z", "%z") && !t.tm_gmtoff); CHECK(READ("+02", "%z") && t.tm_gmtoff == 7200); CHECK(READ("  7:5", "%H:%M") && t.tm_hour == 7 && t.tm_min == 5); CHECK(READ("5%", "%d%%") && !*e); CHECK(READ("mAY", "%b") && t.tm_mon == 4 && !*e); CHECK(READ("Mayor", "%B") && !strcmp(e, "or"));
    CHECK(!READ("24", "%H")); CHECK(!READ("13", "%m")); CHECK(!READ("0", "%d")); CHECK(!READ("x", "%Y")); CHECK(!READ("Foo", "%b")); CHECK(!READ("1-2", "%d/%m")); CHECK(!READ("", "%M")); CHECK(!READ("1", "%Q")); CHECK(!READ("1", "%")); CHECK(READ("", "") && !*e); CHECK(READ("2024 060", "%Y %j") && t.tm_mon == 1 && t.tm_mday == 29 && t.tm_wday == 4);
    int bad = 0; for (long i = 0; i < 20000; i++) { time_t at = i * 104729 * 2 % 3100000000l; const char *f = forms[i % 8]; localtime_r(&at, &u); strftime(b, sizeof b, f, &u); if (!READ(b, f) || *e || t.tm_year != u.tm_year || t.tm_mon != u.tm_mon || t.tm_mday != u.tm_mday || t.tm_hour != u.tm_hour || t.tm_min != u.tm_min || t.tm_sec != u.tm_sec || t.tm_wday != u.tm_wday || t.tm_yday != u.tm_yday) { if (!bad++) printf("strptime: %s as %s\n", b, f); } } CHECK(!bad);
}
static void spans(void) { /* what <sys/time.h> has for struct timeval */
    struct timeval a = {5, 700000}, b = {2, 900000}, c; timeradd(&a, &b, &c); CHECK(c.tv_sec == 8 && c.tv_usec == 600000); timersub(&a, &b, &c); CHECK(c.tv_sec == 2 && c.tv_usec == 800000); CHECK(timercmp(&a, &b, >) && !timercmp(&a, &b, <) && timercmp(&a, &a, ==) && timercmp(&c, &b, <));
    char card[IF_NAMESIZE]; if (if_indextoname(1, card)) CHECK(if_nametoindex(card) == 1); else CHECK(errno == ENXIO);
    CHECK(!if_indextoname(2, card) && errno == ENXIO); CHECK(!if_nametoindex("none") && errno == ENODEV);
    CHECK(timerisset(&c)); timerclear(&c); CHECK(!timerisset(&c) && !c.tv_sec && !c.tv_usec);
}
static void people(void) { /* <pwd.h>, <grp.h>: the one who runs this, root, and nobody */
    struct passwd a, *p = getpwuid(getuid()), *q; struct group h, *g; char b[512], big[4096]; int in = 0;
    CHECK(p && p->pw_uid == getuid() && p->pw_gid == getgid() && *p->pw_name && p->pw_dir[0] == '/' && p->pw_shell[0] == '/'); if (!p) return; /* HOME is /home, another way to the same folder */
    CHECK(!getpwnam_r(p->pw_name, &a, b, sizeof b, &q) && q == &a && a.pw_uid == getuid() && !strcmp(a.pw_dir, p->pw_dir) && a.pw_name >= b && a.pw_shell < b + sizeof b); q = &a; CHECK(getpwnam_r(p->pw_name, &a, b, 8, &q) == ERANGE && !q);
    q = &a; CHECK(!getpwuid_r(54321, &a, b, sizeof b, &q) && !q); errno = 5; CHECK(!getpwnam("nobody-like-this") && !errno); CHECK((g = getgrgid(getgid())) && !strcmp(g->gr_name, "users")); if (g) for (char **m = g->gr_mem; *m; m++) in += !strcmp(*m, a.pw_name);
    CHECK(in == 1); CHECK((p = getpwnam("root")) && !p->pw_uid && !p->pw_gid); CHECK(!getgrnam_r("root", &h, big, sizeof big, &g) && g == &h && !h.gr_gid && !h.gr_mem[0]); CHECK(getgrnam_r("users", &h, big, 12, &g) == ERANGE && !g); CHECK(!getgrnam("none") && !errno);
}
static void known(void) {
    enum { E = REG_EXTENDED }; regex_t r; regmatch_t m[2]; char b[64], small[4]; clock_t from;
    IS("a|ab|abc", E, "xabcd", "1-4"); /* the longest, not the first */ IS("(a|ab)(c|bcd)", E, "abcd", "0-4 0-1 1-4"); IS("(a*)(b*)", E, "aabb", "0-4 0-2 2-4"); IS("(a)|(b)", E, "b", "0-1 - 0-1"); IS("x*", E, "aaa", "0-0");
    IS("a\\{2\\}", 0, "aaa", "0-2"); IS("a{2}", 0, "a{2}", "0-4"); IS("\\(a\\)b", 0, "ab", "0-2 0-1"); IS("a+", 0, "a+", "0-2"); IS("*a", 0, "*a", "0-2"); IS("a\\.b", E, "axb a.b", "4-7"); IS("[]a]+", E, "x]a]", "1-4"); IS("[^]a]", E, "]ab", "2-3"); IS("[a-]+", E, "b-a-", "1-4");
    IS("[[:digit:]]+", E, "ab123c", "2-5"); IS("[[:alpha:]_][[:alnum:]_]*", E, "1 a_9-", "2-5"); IS("[[:space:]]", E, "ab\tc", "2-3"); IS("HeLLo", E | REG_ICASE, "say hEllO", "4-9"); IS("[a-c]+", E | REG_ICASE, "xABCd", "1-4"); IS("^b", E, "a\nb", "no"); IS("^b", E | REG_NEWLINE, "a\nb", "2-3"); IS("a$", E | REG_NEWLINE, "a\nb", "0-1"); IS("a.b", E, "a\nb", "0-3"); IS("a.b", E | REG_NEWLINE, "a\nb", "no"); IS("a[^x]b", E | REG_NEWLINE, "a\nb", "no");
    CHECK(!strcmp(parts("^a", E, "a", REG_NOTBOL), "no") && !strcmp(parts("a$", E, "a", REG_NOTEOL), "no")); CHECK(!regcomp(&r, "b+", E)); m[0].rm_so = 2; m[0].rm_eo = 4; CHECK(!regexec(&r, "bbbbbb", 1, m, REG_STARTEND) && m[0].rm_so == 2 && m[0].rm_eo == 4); m[0].rm_so = 1; m[0].rm_eo = 1; CHECK(regexec(&r, "bbb", 1, m, REG_STARTEND) == REG_NOMATCH); regfree(&r);
    CHECK(error_of("(a", E) == REG_EPAREN && error_of("[a", E) == REG_EBRACK && error_of("a{2", E) == REG_EBRACE && error_of("a{3,2}", E) == REG_BADBR && error_of("[b-a]", E) == REG_ERANGE && error_of("[[:none:]]", E) == REG_ECTYPE && error_of("a\\", E) == REG_EESCAPE && error_of("*a", E) == REG_BADRPT && error_of("\\(a\\)\\1", 0) == REG_ESUBREG);
    size_t need = regerror(REG_EPAREN, NULL, b, sizeof b); CHECK(need == strlen(b) + 1 && *b); need = regerror(REG_EPAREN, NULL, small, sizeof small); CHECK(need == strlen(b) + 1 && strlen(small) == 3);
    char *many = malloc(20001); memset(many, 'a', 20000); many[20000] = 0; from = clock(); CHECK(!regcomp(&r, "(a*)*b|(a|aa)+c", E) && regexec(&r, many, 0, NULL, 0) == REG_NOMATCH); regfree(&r); printf("patterns: the hard one took %ld ms\n", (long)((clock() - from) / 1000)); free(many); /* others need longer than the universe has */
}
static int number(char **p) { char *tab = strchr(*p, '\t'); int n = atoi(*p); *p = tab ? tab + 1 : *p + strlen(*p); return n; }
static char *word(char **p) { char *w = *p, *tab = strchr(w, '\t'); *tab = 0; *p = tab + 1; return w; }
int main(int argc, char **argv) {
    static char line[1024]; int cases = 0, wrong = 0; FILE *f = argc > 1 ? fopen(argv[1], "r") : NULL; known(); times(); spans(); people(); CHECK(program_invocation_name == argv[0]);
    while (f && fgets(line, sizeof line, f)) {
        char *p = line; int flags = number(&p); const char *pattern = word(&p), *text = word(&p); int so = number(&p), eo = number(&p); regex_t r; regmatch_t m[10]; int e = regcomp(&r, pattern, flags); bool ok = !e; cases++;
        if (ok) { e = regexec(&r, text, 10, m, 0); ok = so < 0 ? e == REG_NOMATCH : !e && m[0].rm_so == so && m[0].rm_eo == eo; for (size_t i = 1; ok && !e && i <= r.re_nsub && i < 10; i++) ok = m[i].rm_so < 0 ? m[i].rm_eo < 0 : m[i].rm_so >= so && m[i].rm_so <= m[i].rm_eo && m[i].rm_eo <= eo; regfree(&r); }
        if (!ok && wrong++ < 10) printf("%s (flags %d) in %s: %d, %ld-%ld, not %d-%d\n", pattern, flags, text, e, (long)m[0].rm_so, (long)m[0].rm_eo, so, eo);
    }
    CHECK(cases > 1000 && !wrong);
    openlog("patterns", LOG_PID, LOG_USER); setlogmask(LOG_UPTO(LOG_INFO)); syslog(LOG_WARNING, "one line with %d and %s", 4711, "a word"); syslog(LOG_DEBUG, "not this one"); closelog();
    printf("patterns: %d cases, %d checks, %d failed\n", cases, checks, failed); return failed != 0;
}