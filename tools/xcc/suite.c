/* Runs many programs side by side, each with an end to its time, and writes down what became of them. For tools/mozilla_tests.py, which makes the list and judges.
 *   suite PACK FOLDER JOBS RESULTS WORKERS SECONDS INSIDE
 * PACK    files that are put into FOLDER first: length of the name, length of the file (4 bytes each), name, file. Programs can be started afterwards
 * INSIDE  the folder below FOLDER where the programs begin
 * JOBS    length (4 bytes), then 'F' for one that comes first: they run one after the other before all others, 'H' for one of those that need much memory and never run two at a time, or 'L', then the words of the command, each with a 0 behind it
 *   suite pair PORT INPUT SERVER... -- CLIENT...    starts the server, waits until somebody answers at the port, runs the client with the file INPUT, ends the server. The client's end is its own
 * RESULTS number of the job, code (minus the signal if one ended it), milliseconds, 1 if its time was over, length of its output and of its errors (4 bytes each), then both */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
#define KEEP (1u << 20) /* of what one program writes. The rest is read and forgotten */
struct job { const char *text; uint32_t len; char kind; bool begun; };
struct text { char *p; uint32_t len, room; };
static struct job *jobs;
static uint32_t njobs, done;
static int results, seconds;
static bool heavy_one;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t free_again = PTHREAD_COND_INITIALIZER;

static void die(const char *what) { printf("suite: %s: %s\n", what, strerror(errno)); exit(1); }
static char *slurp(const char *path, size_t *len) {
    struct stat s;
    int fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &s)) die(path);
    char *b = malloc((size_t)s.st_size + 1);
    if (!b) die(path);
    for (*len = 0; *len < (size_t)s.st_size;) { ssize_t n = read(fd, b + *len, (size_t)s.st_size - *len); if (n <= 0) die(path); *len += (size_t)n; }
    close(fd);
    return b;
}
static void put(int fd, const void *p, size_t n) {
    for (const char *b = p; n;) { ssize_t w = write(fd, b, n); if (w <= 0) die("writing"); b += w; n -= (size_t)w; }
}
static uint32_t number(const char *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint32_t unpack(const char *pack, const char *folder) {
    size_t len;
    char *b = slurp(pack, &len), path[1024], last[1024] = "";
    uint32_t n = 0;
    mkdir(folder, 0755);
    for (size_t at = 0; at < len; n++) {
        uint32_t name = number(b + at), size = number(b + at + 4);
        snprintf(path, sizeof path, "%s/%.*s", folder, (int)name, b + at + 8);
        char *end = strrchr(path, '/');
        if (strncmp(path, last, (size_t)(end - path)) || last[end - path]) { /* another folder than the one before */
            for (char *s = path + strlen(folder) + 1; (s = strchr(s, '/')); s++) { *s = 0; if (mkdir(path, 0755) && errno != EEXIST) die(path); *s = '/'; }
            memcpy(last, path, (size_t)(end - path)); last[end - path] = 0;
        }
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) die(path);
        put(fd, b + at + 8 + name, size); close(fd);
        if (size > 4 && !memcmp(b + at + 8 + name, "\177ELF", 4) && chmod(path, 0755)) die(path);
        at += 8 + (size_t)name + size;
    }
    free(b);
    return n;
}
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static bool take(int fd, struct text *t) { /* false: nobody writes any more */
    char b[16384];
    ssize_t n = read(fd, b, sizeof b);
    if (n <= 0) return n < 0 && (errno == EINTR || errno == EAGAIN);
    uint32_t keep = (uint32_t)n < KEEP - t->len ? (uint32_t)n : KEEP - t->len;
    if (t->len + keep > t->room) { t->room = t->len + keep + 65536; if (!(t->p = realloc(t->p, t->room))) die("memory"); }
    memcpy(t->p + t->len, b, keep); t->len += keep;
    return true;
}
static void run(uint32_t number_of, const struct job *j) {
    char **argv = malloc((j->len + 1) * sizeof *argv);
    int argc = 0, out[2], err[2], status = 0, empty = open("/dev/null", O_RDONLY);
    if (!argv) die("memory");
    for (const char *p = j->text; p < j->text + j->len; p += strlen(p) + 1) argv[argc++] = (char *)p;
    argv[argc] = NULL;
    if (pipe(out) || pipe(err)) die("pipe");
    posix_spawn_file_actions_t f;
    posix_spawn_file_actions_init(&f); posix_spawn_file_actions_adddup2(&f, empty, 0); posix_spawn_file_actions_adddup2(&f, out[1], 1); posix_spawn_file_actions_adddup2(&f, err[1], 2);
    pid_t pid;
    long begin = now();
    int e = posix_spawn(&pid, argv[0], &f, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&f); close(empty); close(out[1]); close(err[1]); free(argv);
    struct text t[2] = {{0}};
    struct pollfd p[2] = {{.fd = out[0], .events = POLLIN}, {.fd = err[0], .events = POLLIN}};
    bool late = false;
    while (!e && (p[0].fd >= 0 || p[1].fd >= 0)) {
        long left = begin + seconds * 1000L - now();
        if (left <= 0) { if (late) break; late = true; kill(pid, SIGKILL); begin = now() - seconds * 1000L + 5000; continue; } /* what it had written is still read */
        if (poll(p, 2, (int)left) <= 0) continue;
        for (int i = 0; i < 2; i++) if (p[i].fd >= 0 && p[i].revents && !take(p[i].fd, &t[i])) p[i].fd = -1;
    }
    close(out[0]); close(err[0]);
    if (!e) while (waitpid(pid, &status, 0) < 0 && errno == EINTR);
    int32_t head[6] = {(int32_t)number_of, e ? -1000 - e : WIFSIGNALED(status) ? -WTERMSIG(status) : WEXITSTATUS(status), (int32_t)(now() - begin), late, (int32_t)t[0].len, (int32_t)t[1].len};
    pthread_mutex_lock(&lock);
    put(results, head, sizeof head); put(results, t[0].p, t[0].len); put(results, t[1].p, t[1].len);
    if (++done % 500 == 0) { printf("%u of %u\n", done, njobs); fflush(stdout); }
    pthread_mutex_unlock(&lock);
    free(t[0].p); free(t[1].p);
}
static void *worker(void *none) {
    static uint32_t first;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (first < njobs && jobs[first].begun) first++;
        if (first == njobs) break;
        uint32_t i = first;
        while (i < njobs && (jobs[i].begun || (jobs[i].kind == 'H' && heavy_one))) i++;
        if (i == njobs) { pthread_cond_wait(&free_again, &lock); continue; }
        jobs[i].begun = true;
        if (jobs[i].kind == 'H') heavy_one = true;
        pthread_mutex_unlock(&lock);
        run(i, &jobs[i]);
        pthread_mutex_lock(&lock);
        if (jobs[i].kind == 'H') { heavy_one = false; pthread_cond_broadcast(&free_again); }
    }
    pthread_mutex_unlock(&lock);
    return none;
}
static bool answers(int port) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int s = socket(AF_INET, SOCK_STREAM, 0);
    bool yes = !connect(s, (struct sockaddr *)&a, sizeof a);
    close(s);
    return yes;
}
static int pair(int port, const char *input, char **server) {
    char **client = server;
    pid_t s, c;
    int status = 0, i = 0, none = open("/dev/null", O_RDONLY), in = open(input, O_RDONLY);
    if (in < 0) die(input);
    while (*client && strcmp(*client, "--")) client++;
    if (!*client || !client[1]) return 2;
    *client++ = NULL;
    posix_spawn_file_actions_t f;
    posix_spawn_file_actions_init(&f); posix_spawn_file_actions_adddup2(&f, none, 0); posix_spawn_file_actions_adddup2(&f, 2, 1);
    if (posix_spawn(&s, *server, &f, NULL, server, environ)) die(*server);
    while (!answers(port) && waitpid(s, &status, WNOHANG) == 0) if (usleep(20000), i++ == 1500) break;
    posix_spawn_file_actions_destroy(&f); posix_spawn_file_actions_init(&f); posix_spawn_file_actions_adddup2(&f, in, 0);
    if (posix_spawn(&c, *client, &f, NULL, client, environ)) die(*client);
    while (waitpid(c, &status, 0) < 0 && errno == EINTR);
    kill(s, SIGKILL); waitpid(s, NULL, 0);
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}
int main(int argc, char **argv) {
    if (argc > 6 && !strcmp(argv[1], "pair")) return pair(atoi(argv[2]), argv[3], argv + 4);
    if (argc != 8) { puts("suite PACK FOLDER JOBS RESULTS WORKERS SECONDS INSIDE"); return 2; }
    long begin = now();
    uint32_t files = unpack(argv[1], argv[2]);
    size_t len;
    char *b = slurp(argv[3], &len);
    for (size_t at = 0; at < len; at += 4 + number(b + at)) njobs++;
    if (!(jobs = calloc(njobs + 1, sizeof *jobs))) die("memory");
    njobs = 0;
    for (size_t at = 0; at < len; at += 4 + number(b + at)) jobs[njobs++] = (struct job){b + at + 5, number(b + at) - 1, b[at + 4], false};
    printf("%u files in %ld ms, %u jobs\n", files, now() - begin, njobs); fflush(stdout);
    if ((results = open(argv[4], O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) die(argv[4]);
    seconds = atoi(argv[6]);
    char inside[1100];
    snprintf(inside, sizeof inside, "%s/%s", argv[2], argv[7]);
    if (chdir(inside)) die(inside);
    setenv("TZ", "PST8PDT", 1); setenv("LC_ALL", "en_US.UTF-8", 1); /* as get_environment_overlay() of Mozilla's tests.py */
    pthread_t t[64];
    int n = atoi(argv[5]);
    if (n < 1 || n > 64) n = 4;
    begin = now();
    for (uint32_t i = 0; i < njobs; i++) if (jobs[i].kind == 'F') { jobs[i].begun = true; run(i, &jobs[i]); }
    for (int i = 0; i < n; i++) if (pthread_create(&t[i], NULL, worker, NULL)) die("thread");
    for (int i = 0; i < n; i++) pthread_join(t[i], NULL);
    if (fsync(results) || close(results)) die(argv[4]);
    printf("suite: %u jobs in %ld ms\n", done, now() - begin);
    return 0;
}
