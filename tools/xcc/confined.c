/* What a program can take away from the parts it starts, above all XEV_DENY_OUTSIDE: the program starts itself and says what still works there.
 * Every check is made twice: in a process that is denied nothing it has to succeed, otherwise its failure in the other one would say nothing. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
static int checks, failed; static char *self, folder[200], neighbour[260], secret[260];
static void check(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; printf("confined.c:%d: %s (errno %d)\n", line, what, errno); } }
#define CHECK(x) check(x, #x, __LINE__)

static bool can_read(const char *p) { char b[4]; int fd = open(p, O_RDONLY); bool ok = fd >= 0 && read(fd, b, 1) == 1; if (fd >= 0) close(fd); return ok; }
static bool can_make(const char *p) { int fd = open(p, O_WRONLY | O_CREAT, 0600); if (fd < 0) return false; close(fd); return !unlink(p); }
static bool can_list(const char *p) { DIR *d = opendir(p); if (!d) return false; bool ok = readdir(d) != NULL; closedir(d); return ok; }
static bool local(bool listens) {
    struct sockaddr_un a = {.sun_family = AF_UNIX}; strcpy(a.sun_path, listens ? "/tmp/confined.b" : "/tmp/confined.a"); int s = socket(AF_UNIX, SOCK_STREAM, 0); if (s < 0) return false;
    bool ok = !(listens ? bind(s, (struct sockaddr *)&a, sizeof a) : connect(s, (struct sockaddr *)&a, sizeof a)); close(s); if (listens && ok) unlink(a.sun_path); return ok;
}
static bool can_start(void) { char *av[] = {self, "nothing", NULL}; int pid, st; return !posix_spawn(&pid, self, NULL, NULL, av, environ) && waitpid(pid, &st, 0) == pid && !st; }
static bool can_run(void) { unsigned char *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (p == MAP_FAILED) return false; p[0] = 0xC3; return !mprotect(p, 4096, PROT_READ | PROT_EXEC); }
static bool can_connect(void) { int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return false; close(s); return true; }

/* one letter for each thing that works */
static void tell(int parent) {
    char b[8], a[32] = ""; int n = 0; struct stat st; struct statvfs v; int two[2];
    #define SAY(letter, x) if (x) a[n++] = letter
    SAY('f', can_read(secret)); SAY('t', can_make("/tmp/confined.new")); SAY('T', can_list("/tmp")); SAY('w', can_make(neighbour)); SAY('h', can_list("/home")); SAY('s', !stat(secret, &st)); SAY('v', !statvfs("/home", &v));
    SAY('d', !chdir("/tmp")); SAY('m', !chmod(secret, 0600)); SAY('l', local(false)); SAY('b', local(true)); SAY('k', !kill(parent, SIGCONT)); SAY('p', can_start()); SAY('n', can_connect()); SAY('c', can_run()); SAY('i', open("/dev/microphone", O_RDONLY) >= 0); SAY('e', open("/dev/camera0", O_RDONLY) >= 0);
    a[n++] = '|'; /* and this has to work everywhere */
    SAY('o', can_read(self)); SAY('g', can_list(folder)); SAY('S', can_list("/sys/fonts")); SAY('r', can_read("/dev/urandom")); SAY('0', open("/dev/null", O_WRONLY) >= 0);
    SAY('M', memfd_create("x", 0) >= 0); SAY('P', !socketpair(AF_UNIX, SOCK_STREAM, 0, two)); SAY('H', pread(7, b, 6, 0) == 6 && !memcmp(b, "secret", 6)); SAY('z', can_read("/etc/xevyron.conf")); /* the time zone */
    write(1, a, (size_t)n);
}
static const char *ask(int deny) {
    static char b[64]; char who[16]; int p[2], pid, st, fd = open(secret, O_RDONLY), got = -1; char *av[] = {self, "tell", who, secret, NULL}; snprintf(who, sizeof who, "%d", getpid());
    posix_spawn_file_actions_t f; posix_spawnattr_t a; posix_spawn_file_actions_init(&f); posix_spawnattr_init(&a); CHECK(!posix_spawnattr_setdeny_np(&a, deny) && !posix_spawnattr_getdeny_np(&a, &got) && got == deny); CHECK(!pipe(p));
    posix_spawn_file_actions_adddup2(&f, p[1], 1); posix_spawn_file_actions_adddup2(&f, fd, 7); CHECK(!posix_spawn(&pid, self, &f, &a, av, environ)); close(p[1]); close(fd);
    size_t n = 0; ssize_t r; while ((r = read(p[0], b + n, sizeof b - 1 - n)) > 0) n += (size_t)r; b[n] = 0; close(p[0]); CHECK(waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st)); return b;
}
static void is(int deny, const char *want, int line) { char what[200]; const char *got = ask(deny); snprintf(what, sizeof what, "denied %d: %s, should be %s", deny, got, want); check(!strcmp(got, want), what, line); }
#define IS(deny, want) is(deny, want, __LINE__)
#define ALL "ogSr0MPHz"

int main(int argc, char **argv) {
    self = realpath(argv[0], NULL); snprintf(folder, sizeof folder, "%s", self); *strrchr(folder, '/') = 0; snprintf(neighbour, sizeof neighbour, "%s/confined.new", folder);
    if (argc > 3) { snprintf(secret, sizeof secret, "%s", argv[3]); tell(atoi(argv[2])); return 0; }
    if (argc > 1 && !strcmp(argv[1], "nothing")) return 0;
    if (argc > 1 && !strcmp(argv[1], "wait")) { sleep(20); return 0; }
    if (argc > 1 && !strcmp(argv[1], "middle")) { /* itself denied something, it can still end what it has started, and nothing else */
        char *av[] = {self, "wait", NULL}; int pid, st = 0; bool ok = !posix_spawn(&pid, self, NULL, NULL, av, environ) && !kill(pid, SIGKILL) && waitpid(pid, &st, 0) == pid && kill(getppid(), SIGCONT) == -1 && errno == EPERM; return ok ? 0 : 1; }
    snprintf(secret, sizeof secret, "/home/confined.secret"); int fd = open(secret, O_WRONLY | O_CREAT | O_TRUNC, 0600); CHECK(fd >= 0 && write(fd, "secret", 6) == 6); close(fd);
    struct sockaddr_un a = {.sun_family = AF_UNIX}; strcpy(a.sun_path, "/tmp/confined.a"); unlink(a.sun_path); int l = socket(AF_UNIX, SOCK_STREAM, 0); CHECK(!bind(l, (struct sockaddr *)&a, sizeof a) && !listen(l, 100));
    int other = 1; posix_spawnattr_t x; posix_spawnattr_init(&x); CHECK(posix_spawnattr_setdeny_np(&x, 512) == EINVAL && posix_spawnattr_setdeny_np(&x, -1) == EINVAL && !posix_spawnattr_getdeny_np(&x, &other) && !other);
    close(open("/tmp/confined.data", O_WRONLY | O_CREAT, 0600)); /* so that there is something to see */
    IS(0, "ftTwhsvdmlbkpncie|" ALL);
    IS(XEV_DENY_NET, "ftTwhsvdmbpcie|" ALL);               /* whoever is denied anything ends no other program, and connects to none that is not denied it */
    IS(XEV_DENY_CODE | XEV_DENY_SPAWN, "ftTwhsvdmbnie|" ALL);
    IS(XEV_DENY_MICROPHONE, "ftTwhsvdmbpnce|" ALL);
    IS(XEV_DENY_CAMERA, "ftTwhsvdmbpnci|" ALL);
    IS(XEV_DENY_FILES, "tThvdbpncie|" ALL);
    IS(XEV_DENY_OUTSIDE, "pncie|" ALL);                    /* starting, connections, code, the microphone and the camera are asked for one by one */
    IS(XEV_DENY_OUTSIDE | XEV_DENY_SPAWN | XEV_DENY_NET | XEV_DENY_CODE | XEV_DENY_MICROPHONE | XEV_DENY_CAMERA, "|" ALL);
    char *av[] = {self, "middle", NULL}; int pid, st; posix_spawnattr_setdeny_np(&x, XEV_DENY_SYSTEM); CHECK(!posix_spawn(&pid, self, NULL, &x, av, environ) && waitpid(pid, &st, 0) == pid && !st);
    close(l); unlink(a.sun_path); unlink(secret); unlink("/tmp/confined.data"); printf("confined: %d checks, %d failed\n", checks, failed); return failed != 0;
}
