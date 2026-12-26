/* What came for NSPR and NSS: descriptors that another program is handed, locks on files, semaphores between programs, a thousand open files, how much can be read,
 * how a connection ends, names of computers and protocols, locks on parts of a file against a model, fchdir(), and a clock that never goes back.
 * Prints one line for each thing that is wrong. The program starts itself for the part of the other program. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <semaphore.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
static int checks, failed; static char *self;
static void check(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; printf("sharing.c:%d: %s (errno %d)\n", line, what, errno); } }
#define CHECK(x) check(x, #x, __LINE__)
#define FAILS(x, e) (errno = 0, (x) == -1 && errno == (e))
#define AT(a) (struct sockaddr *)&(a), sizeof(a)
#define FILE_NAME "/tmp/sharing.data"
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static struct sockaddr_in at(unsigned ip, int port) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(ip); return a; }
static int start(const posix_spawn_file_actions_t *f, const char *what, int n) { char b[16]; int pid = -1; char *av[] = {self, (char *)what, b, NULL}; snprintf(b, sizeof b, "%d", n); CHECK(!posix_spawn(&pid, self, f, NULL, av, environ)); return pid; }
static int result(int pid) { int st = -1; return waitpid(pid, &st, 0) == pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1; }

/* one step with a lock on a part, here or in the other program, which gets them through a socket */
struct step { int what, r, e; struct flock l; };
static int files[2] = {-1, -1};
static void do_step(struct step *s) { errno = 0; s->r = s->what == 'c' ? close(files[1]) : s->what == 'o' ? (files[1] = open(FILE_NAME, O_RDWR)) < 0 : s->what == '2' ? dup2(files[0], files[1]) < 0 : fcntl(files[0], s->what, &s->l); s->e = errno; }
static int ranges_other(int to) { struct step s; files[0] = open(FILE_NAME, O_RDWR); while (read(to, &s, sizeof s) == (ssize_t)sizeof s) { do_step(&s); if (write(to, &s, sizeof s) != (ssize_t)sizeof s) return 1; } return 0; }

/* the other program: what it ends with is its answer */
static int other(const char *what, int n) {
    if (!strcmp(what, "has")) return fcntl(n, F_GETFD) < 0 ? errno == EBADF ? 0 : 2 : 1;
    if (!strcmp(what, "write")) return write(n, "handed", 6) == 6 ? 0 : 1;
    if (!strcmp(what, "again")) return result(start(NULL, "has", n)); /* one more generation */
    if (!strcmp(what, "lock")) { int fd = open(FILE_NAME, O_RDWR), r = flock(fd, n); return r ? errno == EWOULDBLOCK ? 1 : 2 : 0; }
    if (!strcmp(what, "post")) { sem_t *a = sem_open("/sharing.a", 0), *b = sem_open("/sharing.b", 0); if (a == SEM_FAILED || b == SEM_FAILED) return 1; for (int i = 0; i < n; i++) { while (sem_wait(a)) {} sem_post(b); } return sem_close(a) || sem_close(b); }
    if (!strcmp(what, "memory")) { sem_t *s = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, n, 0); if (s == MAP_FAILED) return 1; while (sem_wait(s)) {} ((int *)(s + 2))[0] = 4711; return sem_post(s + 1) != 0; }
    if (!strcmp(what, "ranges")) return ranges_other(n);
    return 99;
}

static void t_handed(void) {
    int p[2], q, pid; char b[16]; posix_spawn_file_actions_t f; CHECK(!pipe(p)); CHECK(fcntl(p[1], F_GETFD) == FD_CLOEXEC && FAILS(fcntl(900, F_GETFD), EBADF) && FAILS(fcntl(900, F_SETFD, 0), EBADF)); CHECK(result(start(NULL, "has", p[1])) == 0);
    CHECK(!fcntl(p[1], F_SETFD, 0) && fcntl(p[1], F_GETFD) == 0); CHECK(result(start(NULL, "has", p[1])) == 1 && result(start(NULL, "has", p[0])) == 0); CHECK(result(start(NULL, "again", p[1])) == 1); /* it stays without the mark there */
    CHECK(result(start(NULL, "write", p[1])) == 0 && read(p[0], b, 16) == 6 && !memcmp(b, "handed", 6)); posix_spawn_file_actions_init(&f); CHECK(!posix_spawn_file_actions_addclose(&f, p[1])); CHECK(result(start(&f, "has", p[1])) == 0); posix_spawn_file_actions_destroy(&f);
    q = dup(p[1]); CHECK(fcntl(q, F_GETFD) == FD_CLOEXEC && fcntl(p[1], F_GETFD) == 0); close(q); q = fcntl(p[1], F_DUPFD_CLOEXEC, 700); CHECK(q >= 700 && fcntl(q, F_GETFD) == FD_CLOEXEC && write(q, "x", 1) == 1); CHECK(!fcntl(q, F_SETFD, 0) && result(start(NULL, "has", q)) == 1); close(q);
    int again = fcntl(p[0], F_DUPFD, 700); CHECK(again == q && fcntl(again, F_GETFD) == FD_CLOEXEC); close(again); /* the mark ends with the descriptor, not with the number */
    CHECK(!fcntl(p[1], F_SETFD, FD_CLOEXEC)); pid = start(NULL, "has", p[1]); CHECK(result(pid) == 0); close(p[0]); close(p[1]);
}
static void *unlock_later(void *arg) { usleep(80000); flock(*(int *)arg, LOCK_UN); return NULL; }
static void t_lock(void) {
    int a = open(FILE_NAME, O_CREAT | O_RDWR, 0644), b = open(FILE_NAME, O_RDWR), c; pthread_t t; long from; CHECK(a >= 0 && b >= 0 && !flock(a, LOCK_SH) && !flock(b, LOCK_SH | LOCK_NB)); CHECK(FAILS(flock(a, LOCK_EX | LOCK_NB), EWOULDBLOCK)); CHECK(!flock(b, LOCK_UN) && !flock(a, LOCK_EX | LOCK_NB) && FAILS(flock(b, LOCK_SH | LOCK_NB), EWOULDBLOCK));
    CHECK(result(start(NULL, "lock", LOCK_EX | LOCK_NB)) == 1); CHECK(!pthread_create(&t, NULL, unlock_later, &a)); from = now(); CHECK(!flock(b, LOCK_EX)); from = now() - from; CHECK(from >= 60 && from < 2000); pthread_join(t, NULL);
    c = dup(b); close(b); CHECK(FAILS(flock(a, LOCK_SH | LOCK_NB), EWOULDBLOCK)); close(c); CHECK(!flock(a, LOCK_SH | LOCK_NB)); /* it ends with the last descriptor */ CHECK(!flock(a, LOCK_UN) && result(start(NULL, "lock", LOCK_EX)) == 0 && !flock(a, LOCK_EX | LOCK_NB)); /* and with the program */
    CHECK(FAILS(flock(a, 0), EINVAL) && FAILS(flock(900, LOCK_SH), EBADF)); close(a); unlink(FILE_NAME);
}
static void t_semaphore(void) {
    sem_t *a, *b, *c; int v = -1, pid, fd; sem_unlink("/sharing.a"); sem_unlink("/sharing.b"); CHECK((errno = 0, sem_open("/sharing.a", 0) == SEM_FAILED && errno == ENOENT)); a = sem_open("/sharing.a", O_CREAT | O_EXCL, 0600, 3); b = sem_open("/sharing.b", O_CREAT, 0600, 0); CHECK(a != SEM_FAILED && b != SEM_FAILED);
    if (a == SEM_FAILED || b == SEM_FAILED) return;
    CHECK((errno = 0, sem_open("/sharing.a", O_CREAT | O_EXCL, 0600, 1) == SEM_FAILED && errno == EEXIST)); c = sem_open("/sharing.a", O_CREAT, 0600, 9); CHECK(c != SEM_FAILED && !sem_getvalue(c, &v) && v == 3); CHECK(!sem_close(c)); while (!sem_trywait(a)) {}
    pid = start(NULL, "post", 300); for (int i = 0; i < 300; i++) { sem_post(a); while (sem_wait(b)) {} } CHECK(result(pid) == 0 && !sem_getvalue(a, &v) && !v && !sem_getvalue(b, &v) && !v); CHECK(!sem_unlink("/sharing.a") && !sem_unlink("/sharing.b") && FAILS(sem_unlink("/sharing.a"), ENOENT)); CHECK(!sem_post(a) && !sem_close(a) && !sem_close(b));
    fd = open(FILE_NAME, O_CREAT | O_RDWR | O_TRUNC, 0644); CHECK(fd >= 0 && !ftruncate(fd, 4096) && !fcntl(fd, F_SETFD, 0)); a = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); CHECK(a != MAP_FAILED); if (a == MAP_FAILED) return; /* without a name, in a file that both have in memory */
    CHECK(!sem_init(a, 1, 0) && !sem_init(a + 1, 1, 0)); pid = start(NULL, "memory", fd); usleep(30000); sem_post(a); while (sem_wait(a + 1)) {} CHECK(((int *)(a + 2))[0] == 4711 && result(pid) == 0); munmap(a, 4096); close(fd); unlink(FILE_NAME);
}
static void t_thousand(void) {
    static struct pollfd p[1000]; static int more[1100]; struct rlimit l; int s[2], n = 0, k; long from; char b; fd_set r; struct timeval none = {0, 0}; CHECK(!getrlimit(RLIMIT_NOFILE, &l) && l.rlim_cur == 1024 && FD_SETSIZE == 1024 && !pipe(s)); while (n < 1000 && (p[n].fd = dup(s[0])) >= 0) p[n++].events = POLLIN; CHECK(n == 1000);
    from = now(); CHECK(poll(p, (nfds_t)n, 50) == 0); from = now() - from; CHECK(from >= 45 && from < 1000); FD_ZERO(&r); FD_SET(p[n - 1].fd, &r); CHECK(!select(p[n - 1].fd + 1, &r, NULL, NULL, &none) && !FD_ISSET(p[n - 1].fd, &r)); CHECK(write(s[1], "1", 1) == 1 && poll(p, (nfds_t)n, 1000) == n && p[0].revents == POLLIN && p[n - 1].revents == POLLIN);
    FD_ZERO(&r); FD_SET(p[n - 1].fd, &r); CHECK(select(p[n - 1].fd + 1, &r, NULL, NULL, &none) == 1 && FD_ISSET(p[n - 1].fd, &r)); FD_CLR(p[n - 1].fd, &r); CHECK(!FD_ISSET(p[n - 1].fd, &r)); CHECK(read(p[n - 1].fd, &b, 1) == 1 && b == '1'); CHECK(poll(p, 1025, 0) == -1);
    for (k = 0; k < 1100 && (more[k] = dup(s[0])) >= 0;) k++; CHECK(errno == EMFILE && k < 25 && n + k > 1000); while (k) close(more[--k]); while (n) close(p[--n].fd); close(s[0]); close(s[1]);
}
static int ready(int fd) { int n = -1; return ioctl(fd, FIONREAD, &n) ? -1 : n; }
static void t_ready(void) {
    int p[2], s[2], fd, u = socket(AF_INET, SOCK_DGRAM, 0), l = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0), a = -1; char b[8]; struct sockaddr_in home = at(INADDR_LOOPBACK, 0), name; socklen_t n = sizeof name; struct pollfd w;
    CHECK(!pipe(p) && ready(p[0]) == 0 && write(p[1], "12345", 5) == 5 && ready(p[0]) == 5 && read(p[0], b, 2) == 2 && ready(p[0]) == 3); close(p[0]); close(p[1]); CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, s) && write(s[0], "123", 3) == 3 && ready(s[1]) == 3 && ready(s[0]) == 0); close(s[0]); close(s[1]);
    fd = open(FILE_NAME, O_CREAT | O_RDWR | O_TRUNC | O_SYNC, 0644); CHECK(write(fd, "1234567", 7) == 7 && ready(fd) == 0 && lseek(fd, 3, SEEK_SET) == 3 && ready(fd) == 4); close(fd); unlink(FILE_NAME); CHECK(FAILS(ready(900), EBADF));
    CHECK(!bind(u, AT(home)) && !getsockname(u, (struct sockaddr *)&name, &n)); CHECK(sendto(u, "123", 3, 0, AT(name)) == 3 && sendto(u, "12345", 5, 0, AT(name)) == 5); w.fd = u; w.events = POLLIN; CHECK(poll(&w, 1, 1000) == 1 && ready(u) == 3 && recv(u, b, 8, 0) == 3 && ready(u) == 5); close(u);
    CHECK(!bind(l, AT(home)) && !listen(l, 4) && !getsockname(l, (struct sockaddr *)&name, &n) && !connect(c, AT(name)) && (a = accept(l, NULL, NULL)) >= 0); CHECK(send(c, "abcd", 4, 0) == 4); w.fd = a; CHECK(poll(&w, 1, 1000) == 1 && ready(a) == 4 && ready(c) == 0); close(a); close(c); close(l);
}
static void t_end(void) { /* what close() does with a connection, and an address that names nobody */
    struct linger g = {1, 0}, h = {9, 9}; int l = socket(AF_INET, SOCK_STREAM, 0), c, a = -1, v = 0; char b[8]; struct sockaddr_in any = at(INADDR_ANY, 0), name; socklen_t n = sizeof name, hn = sizeof h, vn = sizeof v; struct pollfd w;
    CHECK(!bind(l, AT(any)) && !listen(l, 4) && !getsockname(l, (struct sockaddr *)&name, &n) && !name.sin_addr.s_addr && name.sin_port); /* 0.0.0.0 as a place to go to is this computer */
    for (int hard = 0; hard < 2; hard++) {
        c = socket(AF_INET, SOCK_STREAM, 0); CHECK(!connect(c, AT(name)) && (a = accept(l, NULL, NULL)) >= 0); CHECK(!getsockopt(c, SOL_SOCKET, SO_LINGER, &h, &hn) && hn == sizeof h && !h.l_onoff);
        if (hard) { CHECK(!setsockopt(c, SOL_SOCKET, SO_LINGER, &g, sizeof g) && !getsockopt(c, SOL_SOCKET, SO_LINGER, &h, &hn) && h.l_onoff && !h.l_linger); }
        close(c); w.fd = a; w.events = POLLIN; CHECK(poll(&w, 1, 2000) == 1); if (hard) CHECK(FAILS(recv(a, b, 8, 0), ECONNRESET)); else CHECK(recv(a, b, 8, 0) == 0); close(a);
    }
    c = socket(AF_INET, SOCK_STREAM, 0); g.l_linger = 2; CHECK(!connect(c, AT(name)) && (a = accept(l, NULL, NULL)) >= 0 && !setsockopt(c, SOL_SOCKET, SO_LINGER, &g, sizeof g)); CHECK(send(c, "last", 4, 0) == 4 && !close(c) && recv(a, b, 8, 0) == 4 && recv(a, b, 8, 0) == 0); close(a); close(l);
    c = socket(AF_INET, SOCK_DGRAM, 0); a = socket(AF_INET, SOCK_DGRAM, 0); n = sizeof name; CHECK(!bind(c, AT(any)) && !getsockname(c, (struct sockaddr *)&name, &n)); CHECK(sendto(a, "udp", 3, 0, AT(name)) == 3); w.fd = c; CHECK(poll(&w, 1, 1000) == 1 && recv(c, b, 8, 0) == 3); CHECK(!getsockopt(c, SOL_SOCKET, SO_RCVBUF, &v, &vn) && v > 1000 && !setsockopt(c, SOL_SOCKET, SO_RCVBUF, &v, sizeof v)); close(a); close(c);
}
static void t_names(void) {
    struct utsname u; char own[256], host[256], port[32]; struct hostent *h; struct protoent *p; struct sockaddr_in a = at(INADDR_LOOPBACK, 8080); unsigned loop = htonl(INADDR_LOOPBACK); struct addrinfo want, *r = NULL;
    CHECK(!gethostname(own, sizeof own) && !uname(&u) && !strcmp(u.nodename, own) && !strcmp(u.machine, "x86_64") && *u.sysname && *u.release); h = gethostbyname(own); CHECK(h && h->h_addrtype == AF_INET && h->h_length == 4 && !memcmp(h->h_addr, &loop, 4)); h = gethostbyname("LocalHost"); CHECK(h && !memcmp(h->h_addr, &loop, 4));
    h = gethostbyaddr(&loop, 4, AF_INET); CHECK(h && !strcmp(h->h_name, "localhost")); CHECK(!getnameinfo(AT(a), host, sizeof host, port, sizeof port, 0) && !strcmp(host, "localhost") && !strcmp(port, "8080")); CHECK(!getnameinfo(AT(a), host, sizeof host, NULL, 0, NI_NUMERICHOST) && !strcmp(host, "127.0.0.1")); CHECK(getnameinfo(AT(a), host, 4, NULL, 0, NI_NUMERICHOST) == EAI_OVERFLOW);
    memset(&want, 0, sizeof want); want.ai_flags = AI_CANONNAME; want.ai_socktype = SOCK_STREAM; CHECK(!getaddrinfo("localhost", "80", &want, &r) && r && r->ai_canonname && !strcmp(r->ai_canonname, "localhost") && ((struct sockaddr_in *)(void *)r->ai_addr)->sin_port == htons(80)); if (r) freeaddrinfo(r);
    p = getprotobyname("tcp"); CHECK(p && p->p_proto == 6); p = getprotobynumber(17); CHECK(p && !strcmp(p->p_name, "udp")); CHECK(!getprotobyname("nothing") && !getprotobynumber(250));
}
static struct step step(int to, int what, int type, long at, long len) { struct step s; memset(&s, 0, sizeof s); s.what = what; s.l.l_type = (short)type; s.l.l_start = at; s.l.l_len = len; if (to < 0) do_step(&s); else { CHECK(write(to, &s, sizeof s) == (ssize_t)sizeof s); CHECK(read(to, &s, sizeof s) == (ssize_t)sizeof s); } return s; }
#define TAKES(to, type, at, len) (step(to, F_SETLK, type, at, len).r == 0)
#define REFUSED(to, type, at, len) (step(to, F_SETLK, type, at, len).e == EAGAIN)
static void t_ranges(void) {
    enum { SIZE = 24 }; /* the last one stands for everything behind it */ static int own[2][SIZE]; int s[2], pid, wrong = 0; struct step x; struct pollfd w; unsigned seed = 4711; char b[SIZE] = {0};
    files[0] = open(FILE_NAME, O_CREAT | O_RDWR | O_TRUNC, 0644); CHECK(write(files[0], b, SIZE) == SIZE && !socketpair(AF_UNIX, SOCK_STREAM, 0, s) && !fcntl(s[1], F_SETFD, 0)); pid = start(NULL, "ranges", s[1]); close(s[1]); int to = s[0];
    CHECK(TAKES(-1, F_WRLCK, 0, 10) && REFUSED(to, F_RDLCK, 9, 1) && TAKES(to, F_WRLCK, 10, 5) && REFUSED(-1, F_WRLCK, 0, 0)); x = step(to, F_GETLK, F_WRLCK, 5, 1); CHECK(!x.r && x.l.l_type == F_WRLCK && x.l.l_start == 0 && x.l.l_len == 10 && x.l.l_pid == getpid()); x = step(-1, F_GETLK, F_RDLCK, 0, 0); CHECK(x.l.l_type == F_WRLCK && x.l.l_start == 10 && x.l.l_len == 5 && x.l.l_pid == pid); x = step(-1, F_GETLK, F_RDLCK, 0, 10); CHECK(x.l.l_type == F_UNLCK);
    CHECK(TAKES(-1, F_UNLCK, 3, 4) && TAKES(to, F_WRLCK, 3, 4) && REFUSED(to, F_WRLCK, 2, 1) && REFUSED(to, F_WRLCK, 7, 1)); /* split */ CHECK(TAKES(to, F_UNLCK, 0, 0) && TAKES(-1, F_WRLCK, 3, 4)); x = step(to, F_GETLK, F_WRLCK, 8, 1); CHECK(x.l.l_start == 0 && x.l.l_len == 10); /* and one again */
    x.what = F_SETLKW; x.l.l_type = F_WRLCK; x.l.l_whence = SEEK_SET; x.l.l_start = 0; x.l.l_len = 1; CHECK(TAKES(to, F_WRLCK, 20, 1)); CHECK(write(to, &x, sizeof x) == (ssize_t)sizeof x); w.fd = to; w.events = POLLIN; CHECK(poll(&w, 1, 60) == 0); /* it waits for us */ CHECK(step(-1, F_SETLKW, F_WRLCK, 20, 1).e == EDEADLK); CHECK(TAKES(-1, F_UNLCK, 0, 1) && poll(&w, 1, 2000) == 1 && read(to, &x, sizeof x) == (ssize_t)sizeof x && !x.r);
    CHECK(TAKES(to, F_UNLCK, 0, 0) && TAKES(-1, F_UNLCK, 0, 0)); CHECK(!step(to, 'o', 0, 0, 0).r && TAKES(to, F_WRLCK, 1, 1) && REFUSED(-1, F_RDLCK, 1, 1) && !step(to, 'c', 0, 0, 0).r && TAKES(-1, F_WRLCK, 1, 1)); /* closing any descriptor of the file */ CHECK(TAKES(-1, F_UNLCK, 0, 0) && !step(to, 'o', 0, 0, 0).r && TAKES(to, F_WRLCK, 1, 1) && !step(to, '2', 0, 0, 0).r && TAKES(-1, F_WRLCK, 1, 1) && TAKES(-1, F_UNLCK, 0, 0));
    CHECK(step(-1, F_SETLK, 9, 0, 1).e == EINVAL && step(-1, F_SETLK, F_RDLCK, -1, 1).e == EINVAL); CHECK(lseek(files[0], 5, SEEK_SET) == 5); memset(&x, 0, sizeof x); x.what = F_SETLK; x.l.l_type = F_WRLCK; x.l.l_whence = SEEK_CUR; x.l.l_len = -2; do_step(&x); CHECK(!x.r); x = step(to, F_GETLK, F_WRLCK, 0, 0); CHECK(x.l.l_start == 3 && x.l.l_len == 2); CHECK(TAKES(-1, F_UNLCK, 0, 0));
    for (int i = 0; i < 6000 && wrong < 5; i++) { /* by chance, compared byte by byte */
        seed = seed * 1103515245 + 12345; unsigned r = seed >> 8; int me = r & 1, type = (int)(r >> 1) % 3, at = (int)(r >> 4) % SIZE, len = (int)(r >> 10) % (SIZE - at), ask = (r >> 16) % 3 == 0, end = len ? at + len : SIZE, bad = -1; if (ask && type == F_UNLCK) type = F_WRLCK;
        for (int k = at; k < end && type != F_UNLCK; k++) if (own[!me][k] == 2 || (type == F_WRLCK && own[!me][k])) { bad = k; break; }
        x = step(me ? to : -1, ask ? F_GETLK : F_SETLK, type, at, len);
        if (ask) { long from = x.l.l_start, till = x.l.l_len ? from + x.l.l_len : SIZE; wrong += x.r != 0; if (bad < 0) wrong += x.l.l_type != F_UNLCK; else { wrong += x.l.l_type == F_UNLCK || x.l.l_pid != (me ? getpid() : pid) || from < 0 || till > SIZE || from >= end || till <= at; for (long k = from; k < till && !wrong; k++) wrong += own[!me][k] != (x.l.l_type == F_WRLCK ? 2 : 1); } }
        else if (bad >= 0) wrong += x.e != EAGAIN; else { wrong += x.r != 0; for (int k = at; k < end; k++) own[me][k] = type == F_UNLCK ? 0 : type == F_WRLCK ? 2 : 1; }
    }
    CHECK(!wrong); CHECK(TAKES(-1, F_UNLCK, 0, 0) && TAKES(to, F_UNLCK, 0, 0) && TAKES(to, F_WRLCK, 0, 0) && REFUSED(-1, F_RDLCK, 1000000, 1)); close(to); CHECK(result(pid) == 0 && TAKES(-1, F_WRLCK, 0, 0)); /* they end with the program */ close(files[0]); unlink(FILE_NAME);
}
static void t_folder(void) { char was[1024], b[1024]; int fd = open(".", O_RDONLY | O_DIRECTORY), file = open(FILE_NAME, O_CREAT | O_RDWR, 0644); CHECK(fd >= 0 && getcwd(was, sizeof was) && !chdir("/tmp") && !fchdir(fd) && getcwd(b, sizeof b) && !strcmp(was, b)); CHECK(FAILS(fchdir(file), ENOTDIR) && FAILS(fchdir(900), EBADF)); close(fd); close(file); unlink(FILE_NAME); }
static pthread_mutex_t clock_lock = PTHREAD_MUTEX_INITIALIZER; static long long seen; static int backwards;
static long long nanoseconds(clockid_t which) { struct timespec t; clock_gettime(which, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
static void *look(void *none) { for (int i = 0; i < 20000; i++) { pthread_mutex_lock(&clock_lock); long long before = seen; pthread_mutex_unlock(&clock_lock); long long t = nanoseconds(CLOCK_MONOTONIC); if (t < before) backwards++; pthread_mutex_lock(&clock_lock); if (t > seen) seen = t; pthread_mutex_unlock(&clock_lock); } return none; }
static void t_clock(void) { pthread_t t[4]; long long a = nanoseconds(CLOCK_REALTIME), b; for (int i = 0; i < 4; i++) CHECK(!pthread_create(&t[i], NULL, look, NULL)); for (int i = 0; i < 4; i++) pthread_join(t[i], NULL); b = nanoseconds(CLOCK_REALTIME); CHECK(!backwards && b > a && b - a < 20000000000ll && b / 1000000000 - time(NULL) < 2); }
int main(int argc, char **argv) {
    static const struct { const char *name; void (*f)(void); } t[] = {{"handed", t_handed}, {"lock", t_lock}, {"semaphore", t_semaphore}, {"thousand", t_thousand}, {"ready", t_ready}, {"end", t_end}, {"names", t_names}, {"ranges", t_ranges}, {"folder", t_folder}, {"clock", t_clock}};
    self = argv[0]; if (argc == 3) return other(argv[1], atoi(argv[2]));
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) { int before = failed; t[i].f(); if (failed != before) printf("sharing: %s FAILED\n", t[i].name); fflush(stdout); }
    printf("sharing: %d checks, %d failed\n", checks, failed); return failed != 0;
}