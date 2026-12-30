/* What came for the library of Rust and for SpiderMonkey: names of sockets, waiting with an end, looking without taking, reading at a place, semaphores, more than a
 * thousand threads, how large a block of memory is, and what the program has used.
 * Prints one line for each thing that is wrong. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <malloc.h>
#include <stdint.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <semaphore.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
static int checks, failed;
static void check(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; printf("sockets.c:%d: %s (errno %d)\n", line, what, errno); } }
#define CHECK(x) check(x, #x, __LINE__)
#define FAILS(x, e) (errno = 0, (x) == -1 && errno == (e))
#define AT(a) (struct sockaddr *)&(a), sizeof(a)
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static int option(int fd, int which) { int v = -1; socklen_t n = sizeof v; return getsockopt(fd, SOL_SOCKET, which, &v, &n) ? -1 : v; }
static struct sockaddr_in home(int port) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a; }
static struct sockaddr_in name(int fd, bool other) { struct sockaddr_in a; socklen_t n = sizeof a; memset(&a, 0, sizeof a); CHECK(!(other ? getpeername : getsockname)(fd, (struct sockaddr *)&a, &n) && n == sizeof a && a.sin_family == AF_INET); return a; }
static void wait_for(int fd, int ms) { struct timeval w = {ms / 1000, ms % 1000 * 1000}, r = {9, 9}; socklen_t n = sizeof r; CHECK(!setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &w, sizeof w) && !getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &r, &n) && r.tv_sec == w.tv_sec && r.tv_usec == w.tv_usec); }

static void t_tcp(void) {
    char b[64]; int l = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0), a, two; struct sockaddr_in any = home(0), at, him; socklen_t n = sizeof him; struct pollfd p; long t;
    CHECK(option(l, SO_TYPE) == SOCK_STREAM && !option(l, SO_ERROR) && !bind(l, AT(any)) && !listen(l, 4)); at = name(l, false); CHECK(at.sin_port && at.sin_addr.s_addr == htonl(INADDR_LOOPBACK)); CHECK(FAILS(getpeername(l, (struct sockaddr *)&him, &n), ENOTCONN));
    two = socket(AF_INET, SOCK_STREAM, 0); CHECK(FAILS(bind(two, AT(at)), EADDRINUSE)); any.sin_addr.s_addr = htonl(0x08080808); CHECK(FAILS(bind(two, AT(any)), EADDRNOTAVAIL)); close(two);
    CHECK(!fcntl(c, F_SETFL, O_NONBLOCK)); int r = connect(c, AT(at)); CHECK(!r || errno == EINPROGRESS); p.fd = c; p.events = POLLOUT; p.revents = 0; CHECK(poll(&p, 1, 2000) == 1 && p.revents & POLLOUT && !option(c, SO_ERROR)); CHECK(FAILS(connect(c, AT(at)), EISCONN));
    a = accept(l, (struct sockaddr *)&him, &n); CHECK(a >= 0 && him.sin_port == name(c, false).sin_port && name(a, true).sin_port == him.sin_port && name(c, true).sin_port == at.sin_port && name(a, false).sin_port == at.sin_port);
    CHECK(FAILS(recv(c, b, 1, 0), EAGAIN)); CHECK(send(a, "abcdef", 6, 0) == 6); p.events = POLLIN; CHECK(poll(&p, 1, 2000) == 1); CHECK(recv(c, b, 3, MSG_PEEK) == 3 && !memcmp(b, "abc", 3)); CHECK(recv(c, b, 9, MSG_PEEK) == 6 && !memcmp(b, "abcdef", 6)); CHECK(recv(c, b, 9, 0) == 6 && FAILS(recv(c, b, 9, MSG_PEEK), EAGAIN));
    CHECK(!fcntl(c, F_SETFL, 0)); wait_for(c, 150); t = now(); CHECK(FAILS(recv(c, b, 1, 0), EAGAIN)); t = now() - t; CHECK(t >= 145 && t < 1000); wait_for(c, 0); struct timeval bad = {0, 1000000}; CHECK(FAILS(setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &bad, sizeof bad), EDOM));
    int one = 1, got = 0; n = sizeof got; CHECK(!setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) && !getsockopt(c, IPPROTO_TCP, TCP_NODELAY, &got, &n) && got);
    CHECK(!shutdown(c, SHUT_RD) && recv(c, b, 1, 0) == 0 && send(c, "x", 1, 0) == 1 && recv(a, b, 1, 0) == 1); CHECK(!shutdown(c, SHUT_WR) && recv(a, b, 1, 0) == 0); close(a); close(c); close(l);
    c = socket(AF_INET, SOCK_STREAM, 0); CHECK(FAILS(getpeername(c, (struct sockaddr *)&him, &n), ENOTCONN) && FAILS(connect(c, AT(at)), ECONNREFUSED)); close(c);
    c = socket(AF_INET, SOCK_STREAM, 0); CHECK(!fcntl(c, F_SETFL, O_NONBLOCK)); r = connect(c, AT(at)); CHECK(r == -1 && (errno == EINPROGRESS || errno == ECONNREFUSED)); if (errno == EINPROGRESS) { p.fd = c; p.events = POLLOUT; CHECK(poll(&p, 1, 2000) == 1 && option(c, SO_ERROR) == ECONNREFUSED); CHECK(!option(c, SO_ERROR)); } close(c);
}
static void t_udp(void) {
    char b[64]; int x = socket(AF_INET, SOCK_DGRAM, 0), y = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = home(0), ax, ay, from; socklen_t n = sizeof from; long t;
    CHECK(option(x, SO_TYPE) == SOCK_DGRAM && !bind(x, AT(a)) && !bind(y, AT(a))); ax = name(x, false); ay = name(y, false); CHECK(ax.sin_port && ay.sin_port && ax.sin_port != ay.sin_port);
    CHECK(sendto(y, "one", 3, 0, AT(ax)) == 3 && sendto(y, "second", 6, 0, AT(ax)) == 6); CHECK(recvfrom(x, b, 64, MSG_PEEK, (struct sockaddr *)&from, &n) == 3 && from.sin_port == ay.sin_port && recv(x, b, 2, MSG_PEEK) == 2); CHECK(recv(x, b, 64, 0) == 3 && !memcmp(b, "one", 3) && recv(x, b, 64, 0) == 6);
    wait_for(x, 120); t = now(); CHECK(FAILS(recv(x, b, 64, 0), EAGAIN)); t = now() - t; CHECK(t >= 115 && t < 1000); CHECK(!fcntl(y, F_SETFL, O_NONBLOCK) && FAILS(recv(y, b, 64, 0), EAGAIN)); CHECK(!connect(y, AT(ax)) && name(y, true).sin_port == ax.sin_port && send(y, "z", 1, 0) == 1 && recv(x, b, 64, 0) == 1); close(x); close(y);
}
static int ip_option(int fd, int which) { int v = -1; socklen_t n = sizeof v; return getsockopt(fd, IPPROTO_IP, which, &v, &n) ? -1 : v; }
static int put(int fd, int which, int v) { return setsockopt(fd, IPPROTO_IP, which, &v, sizeof v); }
static void t_groups(void) { /* what is sent to a group arrives at all who belong to it, at one port */
    char b[64]; int x = socket(AF_INET, SOCK_DGRAM, 0), y = socket(AF_INET, SOCK_DGRAM, 0), z = socket(AF_INET, SOCK_DGRAM, 0), t = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a = home(0), to, from; socklen_t n = sizeof from; unsigned char c = 7;
    struct ip_mreq m; memset(&m, 0, sizeof m); a.sin_addr.s_addr = 0; CHECK(!setsockopt(x, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) && !setsockopt(y, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one) && option(y, SO_REUSEPORT) == 1 && !option(y, SO_REUSEADDR));
    CHECK(!bind(x, AT(a))); a.sin_port = name(x, false).sin_port; CHECK(!bind(y, AT(a)) && FAILS(bind(z, AT(a)), EADDRINUSE)); a.sin_port = 0; CHECK(!bind(z, AT(a))); to = name(x, false); to.sin_addr.s_addr = inet_addr("239.1.2.3");
    CHECK(IN_MULTICAST(ntohl(to.sin_addr.s_addr)) && !IN_MULTICAST(INADDR_LOOPBACK)); m.imr_multiaddr.s_addr = inet_addr("10.0.2.3"); CHECK(FAILS(setsockopt(x, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m), EINVAL)); m.imr_multiaddr = to.sin_addr;
    CHECK(FAILS(setsockopt(t, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m), EINVAL) && FAILS(setsockopt(x, IPPROTO_IP, IP_DROP_MEMBERSHIP, &m, sizeof m), EADDRNOTAVAIL)); m.imr_interface.s_addr = inet_addr("8.8.8.8"); CHECK(FAILS(setsockopt(x, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m), ENODEV)); m.imr_interface.s_addr = 0;
    CHECK(!setsockopt(x, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) && !setsockopt(y, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) && FAILS(setsockopt(y, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m), EADDRINUSE)); wait_for(x, 500); wait_for(y, 500);
    CHECK(sendto(z, "all", 3, 0, AT(to)) == 3 && recvfrom(x, b, 64, 0, (struct sockaddr *)&from, &n) == 3 && !memcmp(b, "all", 3) && from.sin_port == name(z, false).sin_port && recv(y, b, 64, 0) == 3); to.sin_addr.s_addr = inet_addr("239.1.2.4");
    CHECK(sendto(z, "others", 6, 0, AT(to)) == 6 && FAILS(recv(x, b, 64, 0), EAGAIN)); to.sin_addr = m.imr_multiaddr; CHECK(!setsockopt(x, IPPROTO_IP, IP_DROP_MEMBERSHIP, &m, sizeof m) && sendto(z, "one", 3, 0, AT(to)) == 3 && recv(y, b, 64, 0) == 3 && FAILS(recv(x, b, 64, 0), EAGAIN));
    CHECK(ip_option(z, IP_MULTICAST_LOOP) == 1 && !put(z, IP_MULTICAST_LOOP, 0) && !ip_option(z, IP_MULTICAST_LOOP) && sendto(z, "away", 4, 0, AT(to)) == 4 && FAILS(recv(y, b, 64, 0), EAGAIN)); to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(sendto(z, "you", 3, 0, AT(to)) == 3 && recv(y, b, 64, 0) == 3 && FAILS(recv(x, b, 64, 0), EAGAIN)); CHECK(ip_option(z, IP_TTL) == 64 && ip_option(z, IP_MULTICAST_TTL) == 1 && !ip_option(z, IP_TOS) && !put(z, IP_TTL, 9) && !put(t, IP_TOS, 0x10) && ip_option(t, IP_TOS) == 0x10 && ip_option(t, IP_TTL) == 64);
    CHECK(!setsockopt(z, IPPROTO_IP, IP_MULTICAST_TTL, &c, 1) && ip_option(z, IP_MULTICAST_TTL) == 7 && ip_option(z, IP_TTL) == 9 && FAILS(put(z, IP_TTL, 0), EINVAL) && FAILS(put(z, IP_TTL, 256), EINVAL) && FAILS(put(z, 999, 1), ENOPROTOOPT) && !put(z, IP_TTL, -1) && ip_option(z, IP_TTL) == 64);
    CHECK(FAILS(ip_option(open("/dev/null", O_RDWR), IP_TTL), ENOTSOCK)); int f = 0; for (int i = 1; i < 12; i++) { m.imr_multiaddr.s_addr = htonl(0xEF000000u + (unsigned)i); f += !setsockopt(x, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m); } CHECK(f == 8 && errno == ENOBUFS); close(x); close(y); close(z); close(t);
}
static void t_local(void) {
    char b[16]; struct sockaddr_un u = {AF_UNIX, "/tmp/sockets.test"}, w; socklen_t n = sizeof w; int l = socket(AF_UNIX, SOCK_STREAM, 0), c = socket(AF_UNIX, SOCK_STREAM, 0), a = -1, s[2]; long t;
    CHECK(!bind(l, AT(u)) && !listen(l, 2) && !connect(c, AT(u)) && (a = accept(l, NULL, NULL)) >= 0); memset(&w, 0, sizeof w); CHECK(!getsockname(a, (struct sockaddr *)&w, &n) && w.sun_family == AF_UNIX && !strcmp(w.sun_path, u.sun_path)); n = sizeof w; memset(&w, 0, sizeof w); CHECK(!getpeername(c, (struct sockaddr *)&w, &n) && !strcmp(w.sun_path, u.sun_path)); n = sizeof w; CHECK(!getsockname(c, (struct sockaddr *)&w, &n) && n == sizeof w.sun_family);
    wait_for(c, 100); t = now(); CHECK(FAILS(read(c, b, 1), EAGAIN)); t = now() - t; CHECK(t >= 95 && t < 1000); close(a); close(c); close(l); CHECK(!socketpair(AF_UNIX, SOCK_DGRAM, 0, s) && option(s[0], SO_TYPE) == SOCK_DGRAM); close(s[0]); close(s[1]);
    struct pollfd p[2] = {{-1, POLLIN, 77}, {200, POLLIN, 0}}; CHECK(poll(p, 2, 1000) == 1 && !p[0].revents && p[1].revents == POLLNVAL); fd_set in; FD_ZERO(&in); FD_SET(200, &in); struct timeval none = {0, 0}; CHECK(FAILS(select(201, &in, NULL, NULL, &none), EBADF)); CHECK(FAILS(getsockname(200, (struct sockaddr *)&w, &n), EBADF) && FAILS(getsockname(1, (struct sockaddr *)&w, &n), ENOTSOCK));
}
static int file;
static void *place(void *arg) { char b[64], w[64]; long k = (long)arg; memset(w, 'a' + (int)k, 64); for (int i = 0; i < 400; i++) if (pwrite(file, w, 64, k * 64) != 64 || pread(file, b, 64, k * 64) != 64 || memcmp(b, w, 64)) return (void *)1; return NULL; }
static void t_place(void) { /* four threads with one descriptor: none may move the place of the others */
    pthread_t t[4]; void *r; char b[8]; int p[2]; file = open("/tmp/sockets.data", O_RDWR | O_CREAT | O_TRUNC, 0644); CHECK(file >= 0 && write(file, "12345", 5) == 5);
    for (long i = 0; i < 4; i++) CHECK(!pthread_create(&t[i], NULL, place, (void *)i)); for (int i = 0; i < 4; i++) CHECK(!pthread_join(t[i], &r) && !r);
    CHECK(lseek(file, 0, SEEK_CUR) == 5 && pread(file, b, 8, 256) == 0 && pread(file, b, 8, 252) == 4 && FAILS(pread(file, b, 1, -1), EINVAL)); CHECK(!pipe(p) && FAILS(pread(p[0], b, 1, 0), ESPIPE) && FAILS(pwrite(p[1], b, 1, 0), ESPIPE)); close(p[0]); close(p[1]); close(file); unlink("/tmp/sockets.data");
}
static sem_t full, room; static int slot, sum; static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static void *take(void *arg) { (void)arg; for (int i = 0; i < 500; i++) { while (sem_wait(&full)) {} sum += slot; sem_post(&room); } return NULL; }
static void *later(void *arg) { usleep(50000); if (arg) sem_post(&full); else { pthread_mutex_lock(&lock); slot = -1; pthread_cond_signal(&cond); pthread_mutex_unlock(&lock); } return NULL; }
static void t_semaphore(void) {
    pthread_t t; int v = -1; struct timespec w; long from; CHECK(!sem_init(&full, 0, 0) && !sem_init(&room, 0, 1) && !pthread_create(&t, NULL, take, NULL)); for (int i = 1; i <= 500; i++) { while (sem_wait(&room)) {} slot = i; sem_post(&full); } pthread_join(t, NULL); CHECK(sum == 125250);
    CHECK(!sem_getvalue(&room, &v) && v == 1 && !sem_trywait(&room) && FAILS(sem_trywait(&room), EAGAIN)); clock_gettime(CLOCK_REALTIME, &w); w.tv_nsec += 100000000; if (w.tv_nsec >= 1000000000) { w.tv_nsec -= 1000000000; w.tv_sec++; } from = now(); CHECK(FAILS(sem_timedwait(&room, &w), ETIMEDOUT)); from = now() - from; CHECK(from >= 95 && from < 1000); struct timespec far = {1ll << 62, 0}, past = {-5, 0}; /* a time that does not fit into nanoseconds */
    CHECK(!pthread_create(&t, NULL, later, &t) && !sem_timedwait(&full, &far) && !pthread_join(t, NULL) && FAILS(sem_timedwait(&full, &past), ETIMEDOUT)); CHECK(!pthread_create(&t, NULL, later, NULL)); pthread_mutex_lock(&lock); int r = 0; while (slot != -1 && !r) r = pthread_cond_timedwait(&cond, &lock, &far); pthread_mutex_unlock(&lock); CHECK(!r && !pthread_join(t, NULL)); CHECK(!sem_destroy(&full) && !sem_destroy(&room));
}
static void t_folder(void) { /* a program that starts somewhere else, while this one stays */
    int p[2], pid, st; char b[256], before[256], after[256]; char *av[] = {(char *)"pwd", NULL}; posix_spawn_file_actions_t f; mkdir("/tmp/sockets.dir", 0755); getcwd(before, sizeof before);
    CHECK(!pipe(p) && !posix_spawn_file_actions_init(&f) && !posix_spawn_file_actions_adddup2(&f, p[1], 1) && !posix_spawn_file_actions_addchdir(&f, "/tmp/sockets.dir")); CHECK(!posix_spawnp(&pid, "pwd", &f, NULL, av, environ)); close(p[1]); ssize_t n = read(p[0], b, 255); b[n > 0 ? n : 0] = 0; CHECK(!strcmp(b, "/tmp/sockets.dir\n")); CHECK(waitpid(pid, &st, 0) == pid && !st); close(p[0]); posix_spawn_file_actions_destroy(&f);
    posix_spawn_file_actions_init(&f); posix_spawn_file_actions_addchdir(&f, "/tmp/nowhere"); CHECK(posix_spawnp(&pid, "pwd", &f, NULL, av, environ) == ENOENT); posix_spawn_file_actions_destroy(&f); getcwd(after, sizeof after); CHECK(!strcmp(before, after)); rmdir("/tmp/sockets.dir");
    unsigned seen = 0; for (int i = 0; i < 400; i++) { unsigned v = arc4random_uniform(6); CHECK(v < 6); seen |= 1u << v; } CHECK(seen == 63 && arc4random_uniform(1) == 0);
}
static int here; static bool go;
static void *guest(void *arg) { pthread_mutex_lock(&lock); here++; pthread_cond_broadcast(&cond); while (!go) pthread_cond_wait(&cond, &lock); pthread_mutex_unlock(&lock); return arg; }
static void *brief(void *arg) { return arg; }
static void t_many(void) { /* 1200 at the same time, and 3000 that have ended before anybody asks for their results */
    static pthread_t t[3000]; pthread_attr_t a; void *r; int n = 0, wrong = 0; pthread_attr_init(&a); CHECK(!pthread_attr_setstacksize(&a, 32768));
    while (n < 1200 && !pthread_create(&t[n], &a, guest, (void *)(long)n)) n++; CHECK(n == 1200); pthread_mutex_lock(&lock); while (here < n) pthread_cond_wait(&cond, &lock); go = true; pthread_cond_broadcast(&cond); pthread_mutex_unlock(&lock); for (int i = 0; i < n; i++) wrong += pthread_join(t[i], &r) || r != (void *)(long)i; CHECK(!wrong);
    for (int tries = n = 0; n < 3000 && tries < 1000;) if (!pthread_create(&t[n], &a, brief, (void *)(long)n)) n++; else { tries++; usleep(1000); } /* so many may not have had their turn yet */ CHECK(n == 3000); for (int i = 0; i < n; i++) wrong += pthread_join(t[i], &r) || r != (void *)(long)i; CHECK(!wrong);
}
static void t_memory(void) {
    static const size_t sizes[] = {1, 24, 500, 5000, 70000, 3000000}; int wrong = 0;
    for (int i = 0; i < 6; i++) { char *p = malloc(sizes[i]); size_t n = p ? malloc_usable_size(p) : 0; CHECK(n >= sizes[i] && n < sizes[i] * 2 + 64); if (n) memset(p, 85, n); free(p); unsigned char *z = calloc(1, sizes[i]); for (size_t k = 0; z && k < sizes[i]; k++) wrong += z[k] != 0; free(z); } CHECK(!wrong);
    void *p = memalign(4096, 100); CHECK(p && !((uintptr_t)p & 4095) && malloc_usable_size(p) >= 100); free(p); CHECK(malloc_usable_size(NULL) == 0);
    struct rusage a, b; CHECK(!getrusage(RUSAGE_SELF, &a) && a.ru_maxrss > 0); char *big = calloc(1, 200u << 20); CHECK(big != NULL); CHECK(!getrusage(RUSAGE_SELF, &b) && b.ru_maxrss - a.ru_maxrss < 1024); for (volatile char *q = big; q && q < big + (8 << 20); q += 4096) *q = 1; CHECK(!getrusage(RUSAGE_SELF, &b) && b.ru_maxrss - a.ru_maxrss >= 8192 && b.ru_maxrss - a.ru_maxrss < 10000); free(big); /* memory that was only asked for costs nothing */
    CHECK(b.ru_utime.tv_sec * 1000000 + b.ru_utime.tv_usec > 0 && FAILS(getrusage(77, &b), EINVAL)); struct rlimit l; CHECK(!getrlimit(RLIMIT_NOFILE, &l) && l.rlim_cur >= 64 && l.rlim_cur == l.rlim_max); CHECK(!setrlimit(RLIMIT_NOFILE, &l)); l.rlim_cur++; CHECK(FAILS(setrlimit(RLIMIT_NOFILE, &l), EPERM) && FAILS(getrlimit(77, &l), EINVAL));
}
static void t_card(void) { /* the network card, once it has its address, and the clocks */
    struct ifaddrs *l = NULL; char name[IF_NAMESIZE], ip[INET_ADDRSTRLEN]; for (int i = 0; i < 60; i++) { CHECK(!getifaddrs(&l) && l); if (l && l->ifa_addr) break; freeifaddrs(l); l = NULL; usleep(100000); }
    CHECK(l && !l->ifa_next && l->ifa_flags == (IFF_UP | IFF_BROADCAST | IFF_RUNNING) && if_indextoname(1, name) && !strcmp(name, l->ifa_name) && if_nametoindex(name) == 1); if (!l) return;
    CHECK(l->ifa_addr->sa_family == AF_INET && inet_ntop(AF_INET, &((struct sockaddr_in *)l->ifa_addr)->sin_addr, ip, sizeof ip) && !strcmp(ip, "10.0.2.15")); CHECK(inet_ntop(AF_INET, &((struct sockaddr_in *)l->ifa_netmask)->sin_addr, ip, sizeof ip) && !strcmp(ip, "255.255.255.0")); CHECK(inet_ntop(AF_INET, &((struct sockaddr_in *)l->ifa_broadaddr)->sin_addr, ip, sizeof ip) && !strcmp(ip, "10.0.2.255")); freeifaddrs(l);
    struct timespec a, b, c; CHECK(!clock_gettime(CLOCK_MONOTONIC, &a) && !clock_gettime(CLOCK_BOOTTIME, &b) && !clock_gettime(CLOCK_MONOTONIC, &c) && !clock_getres(CLOCK_BOOTTIME, NULL)); long x = a.tv_sec * 1000000000 + a.tv_nsec, y = b.tv_sec * 1000000000 + b.tv_nsec, z = c.tv_sec * 1000000000 + c.tv_nsec; CHECK(x <= y && y <= z); CHECK(FAILS(clock_gettime(4, &a), EINVAL) && FAILS(clock_getres(4, &a), EINVAL));
}
int main(void) {
    static const struct { const char *name; void (*f)(void); } t[] = {{"tcp", t_tcp}, {"udp", t_udp}, {"local", t_local}, {"place", t_place}, {"semaphore", t_semaphore}, {"folder", t_folder}, {"many", t_many}, {"memory", t_memory}, {"card", t_card}, {"groups", t_groups}};
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) { int before = failed; t[i].f(); if (failed != before) printf("sockets: %s FAILED\n", t[i].name); fflush(stdout); }
    printf("sockets: %d checks, %d failed\n", checks, failed); return failed != 0;
}