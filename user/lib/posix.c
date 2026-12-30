/* <unistd.h>, <fcntl.h>, <dirent.h>, <sys/...>: the calls of POSIX for programs that come from elsewhere. Failure is -1 and errno. */
#define XEV_RAW
#define stat k_stat
#define dirent k_dirent
#define pollfd k_pollfd
#define sockaddr k_sockaddr
#include <xev.h>
#undef stat
#undef dirent
#undef pollfd
#undef sockaddr
#undef S_ISUID
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <dirent.h>
#include <dlfcn.h>
#include <pwd.h>
#include <grp.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <termios.h>
#include <netdb.h>
#include <semaphore.h>
#include <syslog.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <sys/camera.h>
#include <sys/mman.h>
#include <sys/un.h>
#include <sys/statvfs.h>
#include <sys/file.h>
#include <sys/utsname.h>
int *__errno(void);
#define errno (*__errno())
static i64 ret(i64 r) { if (r >= 0) return r; errno = (int)-r; return -1; }
#define CALL(...) ((int)ret(SC(__VA_ARGS__)))

/* ---- files ---- */
static mode_t mask = 022;
mode_t umask(mode_t m) { mode_t o = mask; mask = m & 0777; return o; }
static int open_as(const char *path, int fl, mode_t m) {
    struct k_stat st;
    bool fresh = fl & O_CREAT && SC(stat, path, &st) == -ENOENT;
    m &= ~mask;
    i64 fd = SC(open, path, fl);
    if (fd >= 0 && fresh && m != 0644) SC(chmod, path, m);
    return (int)ret(fd);
}
int open(const char *path, int fl, ...) { va_list ap; va_start(ap, fl); mode_t m = fl & O_CREAT ? va_arg(ap, mode_t) : 0; va_end(ap); return open_as(path, fl, m); }
/* Names that begin at an open folder. The kernel knows where it is, also after others have been opened. */
static const char *at(int dir, const char *path, char b[PATH_MAX]) {
    if (*path == '/' || dir == AT_FDCWD) return path;
    if (!*path) { errno = ENOENT; return NULL; }
    if (CALL(fdctl, dir, FD_PATH, b) < 0) return NULL;
    size_t n = strlen(b), l = strlen(path);
    if (n + l + 2 > PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
    b[n] = '/';
    memcpy(b + n + 1, path, l + 1);
    return b;
}
#define AT(dir, path, call) char b_[PATH_MAX]; const char *p = at(dir, path, b_); return p ? call : -1
int openat(int dir, const char *path, int fl, ...) { va_list ap; va_start(ap, fl); mode_t m = fl & O_CREAT ? va_arg(ap, mode_t) : 0; va_end(ap); AT(dir, path, open_as(p, fl, m)); }
int fchdir(int fd) { char b[PATH_MAX]; return CALL(fdctl, fd, FD_PATH, b) < 0 ? -1 : chdir(b); }
int unlinkat(int dir, const char *path, int flags) { AT(dir, path, flags & AT_REMOVEDIR ? rmdir(p) : unlink(p)); }
int mkdirat(int dir, const char *path, mode_t m) { AT(dir, path, mkdir(p, m)); }
int fstatat(int dir, const char *path, struct stat *s, int flags) { AT(dir, path, stat(p, s)); }
int faccessat(int dir, const char *path, int how, int flags) { AT(dir, path, access(p, how)); }
int fchmodat(int dir, const char *path, mode_t m, int flags) { AT(dir, path, chmod(p, m)); }
int renameat(int d1, const char *from, int d2, const char *to) { char b[PATH_MAX]; const char *f = at(d1, from, b); if (!f) return -1; AT(d2, to, CALL(rename, f, p)); }
int fchmod(int fd, mode_t m) { return CALL(fdctl, fd, FD_CHMOD, m & 07777); }
int fchown(int fd, uid_t u, gid_t g) { return CALL(fdctl, fd, FD_CHOWN, (u64)u << 32 | (u32)g); }
static int time_of(const struct timespec t[2], u64 *v) { /* 1: nothing to do. When a file was read is not written down */
    if (t && t[1].tv_nsec == UTIME_OMIT) return 1;
    if (t && t[1].tv_nsec != UTIME_NOW && (t[1].tv_nsec < 0 || t[1].tv_nsec > 999999999)) { errno = EINVAL; return -1; }
    *v = !t || t[1].tv_nsec == UTIME_NOW ? UTIME_NOW_ : (u64)t[1].tv_sec;
    return 0;
}
int utimensat(int dir, const char *path, const struct timespec t[2], int flags) { u64 v; int r = time_of(t, &v); if (r) return MIN(r, 0); AT(dir, path, CALL(utime, p, v)); }
int futimens(int fd, const struct timespec t[2]) { u64 v; int r = time_of(t, &v); return r ? MIN(r, 0) : CALL(fdctl, fd, FD_UTIME, v); }
int utimes(const char *path, const struct timeval t[2]) { struct timespec s[2] = {{0}}; if (t) for (int i = 0; i < 2; i++) s[i] = (struct timespec){t[i].tv_sec, t[i].tv_usec * 1000}; return utimensat(AT_FDCWD, path, t ? s : NULL, 0); }
int statvfs(const char *path, struct statvfs *s) {
    struct statfs k;
    if (CALL(statfs, path, &k)) return -1;
    *s = (struct statvfs){k.block_size, k.block_size, k.blocks, k.free_blocks, k.free_blocks, k.inodes, k.free_inodes, k.free_inodes, 0, 0, NAME_MAX};
    return 0;
}
int fstatvfs(int fd, struct statvfs *s) { char b[PATH_MAX]; return CALL(fdctl, fd, FD_PATH, b) ? -1 : statvfs(b, s); }
long pathconf(const char *path, int what) { if (what == _PC_NAME_MAX) return NAME_MAX; if (what == _PC_PATH_MAX) return PATH_MAX; if (what == _PC_PIPE_BUF) return 4096; if (what == _PC_LINK_MAX) return 1; errno = EINVAL; return -1; }
long fpathconf(int fd, int what) { return pathconf("", what); }
int getentropy(void *b, size_t n) { if (n > 256) { errno = EIO; return -1; } return CALL(random, b, n); }
int creat(const char *path, mode_t m) { return open(path, O_WRONLY | O_CREAT | O_TRUNC, m); }
int close(int fd) { return CALL(close, fd); }
ssize_t read(int fd, void *b, size_t n) { return ret(SC(read, fd, b, n)); }
ssize_t write(int fd, const void *b, size_t n) { return ret(SC(write, fd, b, n)); }
off_t lseek(int fd, off_t at, int from) { return ret(SC(seek, fd, at, from)); }
ssize_t pread(int fd, void *b, size_t n, off_t at) { return ret(SC(pread, fd, b, n, at)); }
ssize_t pwrite(int fd, const void *b, size_t n, off_t at) { return ret(SC(pwrite, fd, b, n, at)); }
int dup(int fd) { return CALL(fdctl, fd, FD_DUP, 0); }
int dup2(int a, int b) { return CALL(dup2, a, b); }
int pipe(int fd[2]) { return CALL(pipe, fd); }
int pipe2(int fd[2], int flags) { /* O_CLOEXEC is so anyway */
    if (flags & ~(O_NONBLOCK | O_CLOEXEC)) { errno = EINVAL; return -1; }
    if (pipe(fd)) return -1;
    if (flags & O_NONBLOCK) for (int i = 0; i < 2; i++) SC(fdctl, fd[i], FD_SETFLAGS, O_NONBLOCK);
    return 0;
}
int isatty(int fd) { if (SC(ttyctl, fd, TTY_ISATTY, 0) == 1) return 1; errno = ENOTTY; return 0; }
int mkfifo(const char *path, mode_t mode) { errno = ENOSYS; return -1; }
int fsync(int fd) { return CALL(sync); }
int fdatasync(int fd) { return CALL(sync); }
void sync(void) { SC(sync); }
int truncate(const char *path, off_t n) { return CALL(truncate, path, n); }
int ftruncate(int fd, off_t n) { return CALL(fdctl, fd, FD_TRUNCATE, n); }
int unlink(const char *path) { return CALL(unlink, path); }
int rmdir(const char *path) { return CALL(rmdir, path); }
int mkdir(const char *path, mode_t m) { int r = CALL(mkdir, path); if (!r && (m & ~mask) != 0755) SC(chmod, path, m & ~mask); return r; }
int chdir(const char *path) { return CALL(chdir, path); }
char *getcwd(char *b, size_t n) { char *m = b; if (!b && !(m = malloc(n = PATH_MAX))) return NULL; if (ret(SC(getcwd, m, n)) >= 0) return m; if (!b) free(m); if (errno == ENAMETOOLONG) errno = ERANGE; return NULL; }
int chmod(const char *path, mode_t m) { return CALL(chmod, path, m & 07777); }
int chown(const char *path, uid_t u, gid_t g) { return CALL(chown, path, u, g); }
int link(const char *from, const char *to) { errno = ENOSYS; return -1; }
int symlink(const char *to, const char *path) { errno = ENOSYS; return -1; }
ssize_t readlink(const char *path, char *b, size_t n) { struct stat s; if (!stat(path, &s)) errno = EINVAL; return -1; }
static int stat_of(i64 r, const struct k_stat *k, struct stat *s) {
    static const mode_t kind[] = {[FT_FILE] = S_IFREG, [FT_DIR] = S_IFDIR, [FT_CHAR] = S_IFCHR, [FT_PIPE] = S_IFIFO, [FT_SOCK] = S_IFSOCK, [FT_PORT] = S_IFIFO, [FT_DISK] = S_IFBLK, [FT_LOCAL] = S_IFSOCK};
    if (r < 0) return (int)ret(r);
    *s = (struct stat){k->dev, k->ino, kind[k->type] | k->mode, k->nlink, k->uid, k->gid, (off_t)k->size, 4096, (blkcnt_t)((k->size + 511) / 512), {k->mtime, 0}, {k->mtime, 0}, {k->ctime, 0}};
    return 0;
}
int stat(const char *path, struct stat *s) { struct k_stat k; return stat_of(SC(stat, path, &k), &k, s); }
int lstat(const char *path, struct stat *s) { return stat(path, s); }
int fstat(int fd, struct stat *s) { struct k_stat k; return stat_of(SC(fstat, fd, &k), &k, s); }
int access(const char *path, int how) {
    struct k_stat s;
    struct cred c;
    int r = CALL(stat, path, &s);
    if (r || !how || SC(cred, &c) < 0) return r;
    u32 m = c.uid == s.uid ? s.mode >> 6 : c.gid == s.gid ? s.mode >> 3 : s.mode;
    if (!c.uid) m = 6 | (s.type == FT_DIR || s.mode & 0111);
    if ((m & (u32)how) == (u32)how) return 0;
    errno = EACCES;
    return -1;
}
static int part_lock(int fd, int what, struct flock *l) {
    static const u32 how[] = {LOCK_SH, LOCK_EX, LOCK_UN};
    off_t from = l->l_start, n = l->l_len, base = 0;
    struct stat s;
    if ((u16)l->l_type > F_UNLCK) { errno = EINVAL; return -1; }
    if (l->l_whence == SEEK_CUR) { if ((base = lseek(fd, 0, SEEK_CUR)) < 0) return -1; }
    else if (l->l_whence == SEEK_END) { if (fstat(fd, &s)) return -1; base = s.st_size; }
    else if (l->l_whence != SEEK_SET) { errno = EINVAL; return -1; }
    if (__builtin_add_overflow(from, base, &from)) { errno = EOVERFLOW; return -1; }
    if (n < 0) { from += n; n = -n; }
    if (from < 0) { errno = EINVAL; return -1; }
    struct filerange k = {(u64)from, (u64)n, how[l->l_type] | (what == F_GETLK ? RANGE_ASK : what == F_SETLK ? LOCK_NB : 0), 0};
    if (CALL(fdctl, fd, FD_RANGE, &k) < 0) return -1;
    if (what != F_GETLK) return 0;
    if (k.how == LOCK_UN) l->l_type = F_UNLCK; else *l = (struct flock){k.how == LOCK_EX ? F_WRLCK : F_RDLCK, SEEK_SET, (off_t)k.from, (off_t)k.size, k.pid};
    return 0;
}
int fcntl(int fd, int what, ...) {
    va_list ap;
    struct flock *l = NULL;
    i64 v = 0;
    va_start(ap, what);
    if (what >= F_GETLK && what <= F_SETLKW) l = va_arg(ap, struct flock *); else v = va_arg(ap, int);
    va_end(ap);
    switch (what) {
    case F_GETLK: case F_SETLK: case F_SETLKW: return part_lock(fd, what, l);
    case F_DUPFD: case F_DUPFD_CLOEXEC: return CALL(fdctl, fd, FD_DUP, v);
    case F_DUPFD_RDONLY: return CALL(fdctl, fd, FD_DUP_READ, v);
    case F_GETFD: { int r = CALL(fdctl, fd, FD_KEEP, 2); return r < 0 ? -1 : r || fd <= 2 ? 0 : FD_CLOEXEC; }
    case F_SETFD: return CALL(fdctl, fd, FD_KEEP, !(v & FD_CLOEXEC)) < 0 ? -1 : 0;
    case F_GETFL: return CALL(fdctl, fd, FD_FLAGS);
    case F_SETFL: return CALL(fdctl, fd, FD_SETFLAGS, v);
    }
    errno = EINVAL;
    return -1;
}

/* <dlfcn.h> */
static const char *dl_error;
void *dlopen(const char *path, int how) { dl_error = "there are no shared libraries on this system"; return NULL; }
void *dlsym(void *library, const char *name) { dl_error = "there are no shared libraries on this system"; return NULL; }
int dlclose(void *library) { dl_error = "this is not a library"; return -1; }
int dladdr(const void *p, Dl_info *out) { return 0; }
char *dlerror(void) { const char *e = dl_error; dl_error = NULL; return (char *)e; }

/* <pwd.h>, <grp.h>: what accounts.c knows, in the form of POSIX. Texts go one after the other into the memory of the caller */
static char *put_text(char **at, char *end, const char *s) {
    size_t n = strlen(s) + 1; char *to = *at;
    if (n > (size_t)(end - to)) return NULL;
    *at = to + n;
    return memcpy(to, s, n);
}
static int person(const char *name, uid_t uid, struct passwd *out, char *buf, size_t n, struct passwd **found) {
    static struct mutex lock; struct account a; char *end = buf + n;
    *found = NULL;
    mutex_lock(&lock); /* account_find() has one table for all threads */
    bool there = account_find(name, uid, &a);
    mutex_unlock(&lock);
    if (!there) return 0;
    out->pw_uid = a.uid; out->pw_gid = a.gid;
    if (!(out->pw_name = put_text(&buf, end, a.name)) || !(out->pw_passwd = put_text(&buf, end, "x")) || !(out->pw_gecos = put_text(&buf, end, a.full)) || !(out->pw_dir = put_text(&buf, end, a.home)) || !(out->pw_shell = put_text(&buf, end, a.shell))) return ERANGE;
    *found = out;
    return 0;
}
int getpwnam_r(const char *name, struct passwd *out, char *buf, size_t n, struct passwd **found) { return person(name, 0, out, buf, n, found); }
int getpwuid_r(uid_t uid, struct passwd *out, char *buf, size_t n, struct passwd **found) { return person(NULL, uid, out, buf, n, found); }
static struct passwd *person_here(const char *name, uid_t uid) {
    static struct passwd p; static char buf[512]; struct passwd *found;
    errno = person(name, uid, &p, buf, sizeof buf, &found);
    return found;
}
struct passwd *getpwnam(const char *name) { return person_here(name, 0); }
struct passwd *getpwuid(uid_t uid) { return person_here(NULL, uid); }
int getgrgid_r(gid_t gid, struct group *out, char *buf, size_t n, struct group **found) {
    char *end = buf + n, **list = (char **)(((uintptr_t)buf + 7) & ~(uintptr_t)7); struct account *all = NULL; int people = 0, in = 0, e = 0;
    *found = NULL;
    if (gid && gid != GID_USERS) return 0;
    if (gid) { if (!(all = malloc(64 * sizeof *all))) return ENOMEM; people = accounts(all, 64); }
    if (n < 8 + (size_t)(people + 1) * sizeof *list) e = ERANGE;
    else {
        buf = (char *)(list + people + 1); out->gr_gid = gid; out->gr_mem = list;
        if (!(out->gr_name = put_text(&buf, end, gid ? "users" : "root")) || !(out->gr_passwd = put_text(&buf, end, "x"))) e = ERANGE;
        for (int i = 0; !e && i < people; i++) if (all[i].gid == gid && !(list[in++] = put_text(&buf, end, all[i].name))) e = ERANGE;
        list[in] = NULL;
    }
    free(all);
    if (!e) *found = out;
    return e;
}
int getgrnam_r(const char *name, struct group *out, char *buf, size_t n, struct group **found) { return getgrgid_r(!strcmp(name, "root") ? 0 : !strcmp(name, "users") ? GID_USERS : (gid_t)-1, out, buf, n, found); }
static struct group *group_here(const char *name, gid_t gid) {
    static struct group g; static char buf[4096]; struct group *found;
    errno = name ? getgrnam_r(name, &g, buf, sizeof buf, &found) : getgrgid_r(gid, &g, buf, sizeof buf, &found);
    return found;
}
struct group *getgrnam(const char *name) { return group_here(name, 0); }
struct group *getgrgid(gid_t gid) { return group_here(NULL, gid); }

/* <syslog.h> */
static const char *log_name;
static int log_options, log_mask = 0xff;
void openlog(const char *name, int options, int facility) { log_name = name; log_options = options; }
void closelog(void) { log_name = NULL; log_options = 0; }
int setlogmask(int m) { int old = log_mask; if (m) log_mask = m; return old; }
void vsyslog(int priority, const char *f, va_list ap) {
    char b[1024], pid[16] = "";
    if (!(log_mask & LOG_MASK(LOG_PRI(priority)))) return;
    vsnprintf(b, sizeof b, f, ap); /* %m is not known here */
    if (log_options & LOG_PID) snprintf(pid, sizeof pid, "[%d]", getpid());
    sys_log("%s%s%s%s", log_name ? log_name : "", pid, log_name || *pid ? ": " : "", b);
    if (log_options & LOG_PERROR) dprintf(2, "%s%s%s%s\n", log_name ? log_name : "", pid, log_name || *pid ? ": " : "", b);
}
void syslog(int priority, const char *f, ...) { va_list ap; va_start(ap, f); vsyslog(priority, f, ap); va_end(ap); }

int flock(int fd, int how) { return CALL(fdctl, fd, FD_LOCK, how); }

struct xev_dir { int fd; struct dirent d; };
DIR *fdopendir(int fd) {
    char b[PATH_MAX];
    DIR *d = CALL(fdctl, fd, FD_PATH, b) < 0 ? NULL : malloc(sizeof *d);
    if (d) d->fd = fd;
    return d;
}
DIR *opendir(const char *path) {
    int fd = open(path, O_RDONLY | O_DIRECTORY);
    DIR *d = fd < 0 ? NULL : fdopendir(fd);
    if (!d && fd >= 0) close(fd);
    return d;
}
int dirfd(DIR *d) { return d->fd; }
struct dirent *readdir(DIR *d) {
    static const u8 kind[] = {[FT_FILE] = DT_REG, [FT_DIR] = DT_DIR, [FT_CHAR] = DT_CHR, [FT_PIPE] = DT_FIFO, [FT_SOCK] = DT_SOCK, [FT_PORT] = DT_FIFO, [FT_DISK] = DT_BLK};
    struct k_dirent k;
    if (ret(SC(readdir, d->fd, &k)) <= 0) return NULL;
    d->d.d_ino = k.ino; d->d.d_type = k.type < ARRAY_LEN(kind) ? kind[k.type] : 0;
    strlcpy(d->d.d_name, k.name, sizeof d->d.d_name);
    return &d->d;
}
int closedir(DIR *d) { int r = close(d->fd); free(d); return r; }
void rewinddir(DIR *d) { SC(seek, d->fd, 0, SEEK_SET); }
int alphasort(const struct dirent **a, const struct dirent **b) { return strcmp((*a)->d_name, (*b)->d_name); }
int scandir(const char *path, struct dirent ***out, int (*want)(const struct dirent *), int (*cmp)(const struct dirent **, const struct dirent **)) {
    DIR *d = opendir(path);
    struct dirent *e, **l = NULL;
    int n = 0;
    if (!d) return -1;
    while ((e = readdir(d))) {
        if (want && !want(e)) continue;
        struct dirent **g = realloc(l, sizeof *l * (size_t)(n + 1)), *c = malloc(sizeof *c);
        if (g) l = g;
        if (!g || !c) { free(c); break; }
        *c = *e;
        l[n++] = c;
    }
    closedir(d);
    if (cmp) qsort(l, (size_t)n, sizeof *l, (int (*)(const void *, const void *))cmp);
    *out = l;
    return n;
}

/* ---- files in memory: <sys/mman.h> ---- */
void *mmap(void *at, size_t n, int prot, int flags, int fd, off_t from) {
    struct mapping m = {.addr = (u64)at, .size = n, .offset = flags & MAP_ANONYMOUS ? 0 : (u64)from, .prot = (u32)prot, .flags = (u32)flags, .fd = fd};
    i64 r = SC(map, &m);
    return r < 0 ? (void *)ret(r) : (void *)r;
}
int munmap(void *at, size_t n) { return CALL(munmap, at, n); }
int mprotect(void *at, size_t n, int prot) { return CALL(vm, VM_PROTECT, at, n, prot); }
int msync(void *at, size_t n, int how) { return CALL(vm, VM_SYNC, at, n); }
int madvise(void *at, size_t n, int what) {
    if (what == MADV_DONTNEED || what == MADV_FREE) return CALL(vm, VM_DROP, at, n);
    if (what >= MADV_NORMAL && what <= MADV_WILLNEED) return 0; /* only hints */
    errno = EINVAL;
    return -1;
}
int memfd_create(const char *name, unsigned flags) { return CALL(memfile); }
static bool shared_name(const char *kind, const char *name, char *out) {
    if (*name == '/') name++;
    if (!*name || strchr(name, '/') || strlen(name) > 200) { errno = EINVAL; return false; }
    snprintf(out, PATH_MAX, "/tmp/%s-%s", kind, name);
    return true;
}
int shm_open(const char *name, int flags, mode_t mode) { char p[PATH_MAX]; return shared_name("shm", name, p) ? open(p, flags, mode) : -1; }
int shm_unlink(const char *name) { char p[PATH_MAX]; return shared_name("shm", name, p) ? unlink(p) : -1; }

/* A semaphore with a name is a small file that everybody has in memory. A process that opens it twice gets the same one twice. */
static struct named { sem_t *s; dev_t dev; ino_t ino; int refs; struct named *next; } *named;
static struct mutex named_lock;
static sem_t *shown(int fd) { /* the file belongs to this function */
    struct stat st = {0};
    struct named *n = NULL;
    for (int i = 0; !fstat(fd, &st) && st.st_size < (off_t)sizeof(sem_t) && i < 1000; i++) usleep(1000); /* somebody is making it at this moment */
    if (st.st_size < (off_t)sizeof(sem_t)) { close(fd); errno = EINVAL; return SEM_FAILED; }
    mutex_lock(&named_lock);
    for (n = named; n && (n->dev != st.st_dev || n->ino != st.st_ino); n = n->next);
    if (!n && (n = malloc(sizeof *n))) {
        *n = (struct named){mmap(NULL, sizeof(sem_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0), st.st_dev, st.st_ino, 0, named};
        if (n->s == MAP_FAILED) { free(n); n = NULL; } else named = n;
    }
    if (n) n->refs++;
    mutex_unlock(&named_lock);
    int e = errno;
    close(fd);
    errno = e;
    return n ? n->s : SEM_FAILED;
}
sem_t *sem_open(const char *name, int flags, ...) {
    char p[PATH_MAX];
    va_list ap;
    va_start(ap, flags);
    mode_t mode = flags & O_CREAT ? va_arg(ap, mode_t) : 0;
    sem_t fresh = {flags & O_CREAT ? va_arg(ap, unsigned) : 0};
    va_end(ap);
    if (!shared_name("sem", name, p)) return SEM_FAILED;
    if (fresh.v > SEM_VALUE_MAX) { errno = EINVAL; return SEM_FAILED; }
    for (;;) {
        int fd = flags & O_CREAT ? open(p, O_RDWR | O_CREAT | O_EXCL, mode) : -1;
        if (fd >= 0) {
            if (write(fd, &fresh, sizeof fresh) == sizeof fresh) return shown(fd);
            int e = errno;
            unlink(p); close(fd);
            errno = e;
            return SEM_FAILED;
        }
        if (flags & O_CREAT && (errno != EEXIST || flags & O_EXCL)) return SEM_FAILED;
        if ((fd = open(p, O_RDWR)) >= 0) return shown(fd);
        if (errno != ENOENT || !(flags & O_CREAT)) return SEM_FAILED; /* otherwise it was removed in between: once more */
    }
}
int sem_close(sem_t *s) {
    mutex_lock(&named_lock);
    struct named **pp = &named, *n;
    while (*pp && (*pp)->s != s) pp = &(*pp)->next;
    if ((n = *pp) && !--n->refs) { *pp = n->next; munmap(n->s, sizeof(sem_t)); free(n); }
    mutex_unlock(&named_lock);
    if (!n) { errno = EINVAL; return -1; }
    return 0;
}
int sem_unlink(const char *name) { char p[PATH_MAX]; return shared_name("sem", name, p) ? unlink(p) : -1; }

/* ---- processes and users ---- */
pid_t getpid(void) { return (pid_t)SC(getpid); }
pid_t getppid(void) { int me = getpid(), r = 0; struct procinfo *p = malloc(256 * sizeof *p); int n = p ? (int)SC(proclist, p, 256) : 0; for (int i = 0; i < n; i++) if (p[i].pid == me) r = p[i].ppid; free(p); return r; }
static struct cred me(void) { struct cred c = {0}; SC(cred, &c); return c; }
uid_t geteuid(void) { return me().uid; }
uid_t getuid(void) { return me().ruid; }
gid_t getegid(void) { return me().gid; }
gid_t getgid(void) { return me().gid; }
pid_t fork(void) { errno = ENOSYS; return -1; }
int kill(int pid, int sig) { return sig ? CALL(kill, pid, sig == SIGSTOP || sig == SIGTSTP ? KILL_STOP : sig == SIGCONT ? KILL_CONTINUE : KILL_END) : getpid() == pid ? 0 : CALL(kill, pid, KILL_CONTINUE); }
pid_t waitpid(pid_t pid, int *status, int how) {
    int st = 0;
    pid_t r = CALL(waitpid, pid, &st, how & WNOHANG);
    if (r > 0 && status) *status = st >= 128 && st < 160 ? st - 128 : (st & 255) << 8;
    return r;
}
pid_t wait(int *status) { return waitpid(-1, status, 0); }
unsigned sleep(unsigned s) { SC(sleep, s * 1000000000ull); return 0; }
int usleep(useconds_t us) { SC(sleep, us * 1000ull); return 0; }
int gethostname(char *b, size_t n) { if (!config_get("hostname", b, n)) strlcpy(b, "xevyron", n); return 0; }
static long phys_pages(bool unused) { struct sysinfo s; return SC(sysinfo, &s) < 0 ? -1 : (long)((unused ? s.mem_free : s.mem_total) / PAGE_SIZE); }
int getpagesize(void) { return PAGE_SIZE; }
int uname(struct utsname *u) {
    struct sysinfo s;
    if (CALL(sysinfo, &s) < 0) return -1;
    const char *number = strrchr(s.version, ' ');
    memset(u, 0, sizeof *u);
    strlcpy(u->sysname, "Xevyron", sizeof u->sysname);
    gethostname(u->nodename, sizeof u->nodename);
    strlcpy(u->release, number ? number + 1 : s.version, sizeof u->release);
    strlcpy(u->version, s.version, sizeof u->version);
    strlcpy(u->machine, "x86_64", sizeof u->machine);
    return 0;
}
int getrlimit(int what, struct rlimit *r) {
    if (what != RLIMIT_STACK && what != RLIMIT_CORE && what != RLIMIT_NOFILE) { errno = EINVAL; return -1; }
    r->rlim_cur = r->rlim_max = what == RLIMIT_STACK ? USER_STACK_SIZE : what == RLIMIT_NOFILE ? MAX_FDS : 0;
    return 0;
}
int setrlimit(int what, const struct rlimit *r) {
    struct rlimit now;
    if (getrlimit(what, &now)) return -1;
    if (r->rlim_cur != now.rlim_cur || r->rlim_max != now.rlim_max) { errno = EPERM; return -1; }
    return 0;
}
int getrusage(int who, struct rusage *u) { if (who != RUSAGE_SELF) { errno = EINVAL; return -1; } return getprusage(getpid(), u); }
int getprusage(pid_t process, struct rusage *u) {
    int n, found = 0;
    struct procinfo *p = malloc(256 * sizeof *p);
    if (!p) return -1;
    memset(u, 0, sizeof *u);
    n = (int)SC(proclist, p, 256);
    for (int i = 0; i < n; i++) if (p[i].pid == process) { found = 1; u->ru_utime = (struct timeval){(time_t)(p[i].cpu_ns / 1000000000), (long)(p[i].cpu_ns % 1000000000 / 1000)}; u->ru_maxrss = (long)(p[i].mem_bytes / 1024); }
    free(p);
    if (!found) { errno = ESRCH; return -1; }
    return 0;
}
long sysconf(int what) { return what == _SC_PAGESIZE ? 4096 : what == _SC_NPROCESSORS_ONLN || what == _SC_NPROCESSORS_CONF ? SC(cpuload, NULL, 0) : what == _SC_PHYS_PAGES || what == _SC_AVPHYS_PAGES ? phys_pages(what == _SC_AVPHYS_PAGES) : what == _SC_OPEN_MAX ? MAX_FDS : what == _SC_CLK_TCK ? 100 : what == _SC_HOST_NAME_MAX ? 255 : what == _SC_GETPW_R_SIZE_MAX ? 512 : what == _SC_GETGR_R_SIZE_MAX ? 4096 : -1; }
int posix_spawn_file_actions_init(posix_spawn_file_actions_t *f) { *f = (posix_spawn_file_actions_t){.fd = {0, 1, 2}}; return 0; }
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *f) { free(f->folder); f->folder = NULL; return 0; }
int posix_spawn_file_actions_addchdir(posix_spawn_file_actions_t *f, const char *path) { /* after another one it begins there */
    char *p = NULL;
    if (f->folder && *path != '/') { if (asprintf(&p, "%s/%s", f->folder, path) < 0) return ENOMEM; } else if (!(p = strdup(path))) return ENOMEM;
    free(f->folder);
    f->folder = p;
    return 0;
}
int posix_spawn_file_actions_addchdir_np(posix_spawn_file_actions_t *f, const char *path) { return posix_spawn_file_actions_addchdir(f, path); }
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *f, int from, int to) {
    int i = 0;
    if (from < 0 || to < 0 || to >= MAX_FDS) return EBADF;
    if (from <= 2) from = f->fd[from]; else for (int k = 0; k < f->n; k++) if (f->more[k].to == from) { from = f->more[k].from; break; } /* one that was made by the action before */
    if (to <= 2) { f->fd[to] = from; return 0; }
    while (i < f->n && f->more[i].to != to) i++;
    if (i == (int)ARRAY_LEN(f->more)) return ENOMEM;
    f->more[i].from = from; f->more[i].to = to;
    f->n = MAX(f->n, i + 1);
    return 0;
}
int posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *f, int fd) {
    if (fd >= 0 && fd < 3) { f->fd[fd] = -1; return 0; }
    int i = 0;
    while (i < f->n && f->more[i].to != fd) i++;
    if (SC(fdctl, fd, FD_KEEP, 2) <= 0) { if (i < f->n) f->more[i] = f->more[--f->n]; return 0; } /* the new process would not get it anyway */
    if (i == (int)ARRAY_LEN(f->more)) return ENOMEM;
    f->more[i].from = -1; f->more[i].to = fd;
    f->n = MAX(f->n, i + 1);
    return 0;
}
int posix_spawnattr_init(posix_spawnattr_t *a) { *a = 0; return 0; }
int posix_spawnattr_destroy(posix_spawnattr_t *a) { return 0; }
int posix_spawnattr_setdeny_np(posix_spawnattr_t *a, int deny) { if (deny & ~(DENY_NET | DENY_FILES | DENY_SOUND | DENY_SPAWN | DENY_SYSTEM | DENY_CODE | DENY_OUTSIDE | DENY_MICROPHONE | DENY_CAMERA)) return EINVAL; *a = deny; return 0; }
int posix_spawnattr_getdeny_np(const posix_spawnattr_t *a, int *deny) { *deny = *a; return 0; }
int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *f, const posix_spawnattr_t *a, char *const argv[], char *const env[]) {
    struct spawn_opts o = {.fds = {0, 1, 2}, .envp = env, .flags = SPAWN_KEEP, .deny = a ? (u32)*a : 0};
    if (f) for (int i = 0; i < 3; i++) o.fds[i] = f->fd[i];
    char b[PATH_MAX];
    if (f && f->folder) { /* a name without / at its beginning is looked for from there */
        o.flags |= SPAWN_FOLDER; o.folder = f->folder;
        if (*path && *path != '/') { if (snprintf(b, sizeof b, "%s/%s", f->folder, path) >= (int)sizeof b) return ENAMETOOLONG; path = b; }
    }
    if (f && f->n) { o.flags |= SPAWN_MORE; o.more = (const struct spawn_fd *)f->more; o.nmore = (u64)f->n; }
    fflush(NULL);
    int r = spawn_with(path, argv, &o);
    if (r < 0) return -r;
    if (pid) *pid = r;
    return 0;
}
static bool look_for(const char *name, char *out) {
    const char *p = getenv("PATH");
    struct k_stat s;
    if (strchr(name, '/')) { strlcpy(out, name, PATH_MAX); return true; }
    for (p = p && *p ? p : "/bin:/apps"; *p;) {
        size_t n = strcspn(p, ":");
        snprintf(out, PATH_MAX, "%.*s/%s", (int)n, p, name);
        if (!SC(stat, out, &s) && s.type == FT_FILE) return true;
        p += n + (p[n] == ':');
    }
    return false;
}
int posix_spawnp(pid_t *pid, const char *name, const posix_spawn_file_actions_t *f, const posix_spawnattr_t *a, char *const argv[], char *const env[]) { char p[PATH_MAX]; return look_for(name, p) ? posix_spawn(pid, p, f, a, argv, env) : ENOENT; }
int execve(const char *path, char *const argv[], char *const env[]) {
    int pid, st = 0, e = posix_spawn(&pid, path, NULL, NULL, argv, env);
    if (e) { errno = e; return -1; }
    for (int i = 0; i < MAX_FDS; i++) SC(close, i); /* readers at the other end of a pipe must not wait for this process */
    SC(waitpid, pid, &st, 0);
    _exit(st);
}
int execv(const char *path, char *const argv[]) { return execve(path, argv, environ); }
int execvp(const char *name, char *const argv[]) { char p[PATH_MAX]; if (!look_for(name, p)) { errno = ENOENT; return -1; } return execve(p, argv, environ); }

char *optarg;
int optind = 1, opterr = 1, optopt;
int getopt(int argc, char *const argv[], const char *options) {
    static int at;
    if (!at) { if (optind >= argc || argv[optind][0] != '-' || !argv[optind][1]) return -1; if (!strcmp(argv[optind], "--")) { optind++; return -1; } at = 1; }
    int c = argv[optind][at++];
    const char *o = c == ':' ? NULL : strchr(options, c);
    bool last = !argv[optind][at];
    if (o && o[1] == ':') {
        optarg = last ? NULL : argv[optind] + at;
        optind++; at = 0;
        if (last && o[2] != ':') { if (optind < argc) optarg = argv[optind++]; else { optopt = c; if (opterr && *options != ':') fprintf(stderr, "%s: -%c needs a value\n", argv[0], c); return *options == ':' ? ':' : '?'; } }
        return c;
    }
    if (last) { optind++; at = 0; }
    if (!o) { optopt = c; if (opterr && *options != ':') fprintf(stderr, "%s: there is no option -%c\n", argv[0], c); return '?'; }
    return c;
}

/* ---- waiting, time, terminals ---- */
int poll(struct pollfd *p, nfds_t n, int ms) {
    int r = CALL(poll, p, n, (i64)ms);
    for (nfds_t i = 0; r > 0 && i < n; i++) if (p[i].revents & POLLNVAL) p[i].revents = POLLNVAL; /* the kernel says POLLERR as well, for programs that know only that */
    return r;
}
int select(int n, fd_set *in, fd_set *out, fd_set *bad, struct timeval *w) {
    struct pollfd p[FD_SETSIZE];
    int k = 0, r;
    for (int i = 0; i < n && i < FD_SETSIZE; i++) { short e = (short)((in && FD_ISSET(i, in) ? POLLIN : 0) | (out && FD_ISSET(i, out) ? POLLOUT : 0)); if (e) p[k++] = (struct pollfd){i, e, 0}; }
    if ((r = poll(p, (nfds_t)k, w ? w->tv_sec > 2000000 ? 2000000000 : (int)(w->tv_sec * 1000 + (w->tv_usec + 999) / 1000) : -1)) < 0) return r;
    for (int i = 0; i < k; i++) if (p[i].revents & POLLNVAL) { errno = EBADF; return -1; }
    if (in) FD_ZERO(in);
    if (out) FD_ZERO(out);
    if (bad) FD_ZERO(bad);
    for (int i = r = 0; i < k; i++) {
        if (p[i].events & POLLIN && p[i].revents & (POLLIN | POLLHUP | POLLERR)) { FD_SET(p[i].fd, in); r++; }
        if (p[i].events & POLLOUT && p[i].revents & (POLLOUT | POLLERR)) { FD_SET(p[i].fd, out); r++; }
    }
    return r;
}
int gettimeofday(struct timeval *t, void *zone) { i64 us = SC(clock, CLOCK_REALTIME_NS) / 1000; t->tv_sec = us / 1000000; t->tv_usec = us % 1000000; return 0; }
int tcgetattr(int fd, struct termios *t) {
    i64 m = SC(ttyctl, fd, TTY_GETMODE, 0);
    if (m < 0) { errno = ENOTTY; return -1; }
    memset(t, 0, sizeof *t);
    t->c_iflag = ICRNL; t->c_oflag = OPOST | ONLCR; t->c_cflag = CS8;
    t->c_lflag = m == TTY_COOKED ? ISIG | ICANON | ECHO | ECHOE | IEXTEN : 0;
    t->c_cc[VMIN] = 1;
    return 0;
}
int tcsetattr(int fd, int when, const struct termios *t) {
    i64 r = SC(ttyctl, fd, TTY_SETMODE, (t->c_lflag & (ICANON | ECHO)) == (ICANON | ECHO) ? TTY_COOKED : TTY_RAW);
    i64 f = SC(fdctl, fd, FD_FLAGS);
    if (r >= 0) SC(fdctl, fd, FD_SETFLAGS, t->c_lflag & ICANON || t->c_cc[VMIN] ? f & ~O_NONBLOCK : f | O_NONBLOCK);
    return (int)ret(r);
}
_Static_assert(sizeof(struct camera_info) == sizeof(struct camerainfo) && sizeof(struct camera_mode) == sizeof(struct cameramode) && sizeof(struct camera_picture) == sizeof(struct cameraframe), "the kernel gets them as they are");
int camera_getinfo(int number, struct camera_info *info) { return CALL(camera, CAMERA_INFO, number, info); }
int camera_getmodes(int number, struct camera_mode *modes, int room) { return CALL(camera, CAMERA_MODES, number, modes, MAX(room, 0)); }
int camera_start(int fd, const struct camera_mode *mode) { return CALL(camera, CAMERA_START, fd, mode); }
int camera_picture(int fd, struct camera_picture *picture) { return CALL(camera, CAMERA_FRAME, fd, picture); }
int ioctl(int fd, unsigned long what, ...) {
    va_list ap;
    va_start(ap, what);
    void *p = va_arg(ap, void *);
    va_end(ap);
    if (what == TIOCGWINSZ) { i64 s = SC(ttyctl, fd, TTY_GETSIZE, 0); if (s <= 0) { errno = ENOTTY; return -1; } *(struct winsize *)p = (struct winsize){(unsigned short)s, (unsigned short)(s >> 16), 0, 0}; return 0; }
    if (what == SNDCTL_DSP_GETODELAY) { int n = CALL(fdctl, fd, FD_QUEUED, 0); if (n < 0) return -1; *(int *)p = n; return 0; }
    if (what == SNDCTL_MICROPHONE_INFO) return CALL(audio, AUDIO_INPUT, p);
    if (what == FIONREAD) { i64 n = ret(SC(fdctl, fd, FD_READY)); if (n < 0) return -1; *(int *)p = (int)MIN(n, 0x7FFFFFFFl); return 0; }
    if (what == FIONBIO) { i64 f = SC(fdctl, fd, FD_FLAGS); return CALL(fdctl, fd, FD_SETFLAGS, *(int *)p ? f | O_NONBLOCK : f & ~O_NONBLOCK); }
    errno = EINVAL;
    return -1;
}

/* ---- the network ---- */
enum { KEEPALIVE = 2, BROADCAST = 4, NODELAY = 8 }; /* with SOCK_REUSE: what a socket remembers. The network never waits to put small pieces together, and does not ask a silent peer */
static bool from_in(const struct sockaddr *a, struct k_sockaddr *k) { const struct sockaddr_in *i = (const void *)a; if (!a || a->sa_family != AF_INET) { errno = EAFNOSUPPORT; return false; } *k = (struct k_sockaddr){ntohl(i->sin_addr.s_addr), ntohs(i->sin_port), 0}; return true; }
static void to_in(const struct k_sockaddr *k, struct sockaddr *a, socklen_t *n) { if (!a || !n) return; struct sockaddr_in i = {.sin_family = AF_INET, .sin_port = htons(k->port), .sin_addr = {htonl(k->ip)}}; memcpy(a, &i, MIN(*n, sizeof i)); *n = sizeof i; }
static bool is_local(int fd) { struct k_stat k; return !SC(fstat, fd, &k) && k.type == FT_LOCAL; }
static int fresh(int fd, int flags) { if (fd >= 0 && flags & SOCK_NONBLOCK) SC(fdctl, fd, FD_SETFLAGS, O_NONBLOCK); return fd; }
static bool local_name(const struct sockaddr *a, socklen_t n, char out[108]) { /* names that begin with a zero ("abstract") get an @ instead */
    const struct sockaddr_un *u = (const void *)a;
    size_t l = n > sizeof(sa_family_t) ? MIN(n - sizeof(sa_family_t), sizeof u->sun_path) : 0;
    if (!a || a->sa_family != AF_UNIX || !l) { errno = EINVAL; return false; }
    bool hidden = !u->sun_path[0] && l > 1;
    out[0] = '@';
    if (hidden) { size_t k = strnlen(u->sun_path + 1, l - 1); memcpy(out + 1, u->sun_path + 1, k); out[k + 1] = 0; }
    else { size_t k = strnlen(u->sun_path, l); if (k > 107) { errno = ENAMETOOLONG; return false; } memcpy(out, u->sun_path, k); out[k] = 0; }
    return true;
}
int socket(int family, int kind, int protocol) {
    if (family != AF_INET && family != AF_UNIX) { errno = EAFNOSUPPORT; return -1; }
    return fresh(family == AF_UNIX ? CALL(local, LOCAL_NEW, kind & 15) : CALL(socket, kind & 15), kind);
}
int socketpair(int family, int kind, int protocol, int fd[2]) {
    if (family != AF_UNIX) { errno = EAFNOSUPPORT; return -1; }
    if (CALL(local, LOCAL_PAIR, kind & 15, fd) < 0) return -1;
    fresh(fd[0], kind); fresh(fd[1], kind);
    return 0;
}
int connect(int fd, const struct sockaddr *a, socklen_t n) { struct k_sockaddr k; char name[108]; if (a && a->sa_family == AF_UNIX) return local_name(a, n, name) ? CALL(local, LOCAL_CONNECT, fd, name) : -1; return from_in(a, &k) ? CALL(connect, fd, &k) : -1; }
int bind(int fd, const struct sockaddr *a, socklen_t n) { struct k_sockaddr k; char name[108]; if (a && a->sa_family == AF_UNIX) return local_name(a, n, name) ? CALL(local, LOCAL_BIND, fd, name) : -1; return from_in(a, &k) ? CALL(bind, fd, &k) : -1; }
int listen(int fd, int waiting) { return is_local(fd) ? CALL(local, LOCAL_LISTEN, fd, waiting) : CALL(listen, fd, waiting); }
int accept4(int fd, struct sockaddr *a, socklen_t *n, int flags) {
    struct k_sockaddr k = {0};
    if (is_local(fd)) { sa_family_t u = AF_UNIX; int r = CALL(local, LOCAL_ACCEPT, fd); if (r >= 0 && a && n) { memcpy(a, &u, MIN(*n, sizeof u)); *n = sizeof u; } return fresh(r, flags); }
    int r = CALL(accept, fd, &k);
    if (r >= 0) to_in(&k, a, n);
    return fresh(r, flags);
}
int accept(int fd, struct sockaddr *a, socklen_t *n) { return accept4(fd, a, n, 0); }
int shutdown(int fd, int how) { return is_local(fd) ? CALL(local, LOCAL_SHUTDOWN, fd, how + 1) : CALL(sockctl, fd, SOCK_END, how + 1); }
static int name_of(int fd, int which, struct sockaddr *a, socklen_t *n) {
    if (!is_local(fd)) { struct k_sockaddr k; int r = CALL(sockctl, fd, which, &k); if (!r) to_in(&k, a, n); return r; }
    struct sockaddr_un u = {.sun_family = AF_UNIX};
    if (CALL(sockctl, fd, which, u.sun_path)) return -1;
    size_t l = strlen(u.sun_path), all = sizeof(sa_family_t) + (l ? l + (*u.sun_path != '@') : 0); /* the zero at the end counts, but not for a hidden name */
    if (*u.sun_path == '@') *u.sun_path = 0;
    memcpy(a, &u, MIN((size_t)*n, all));
    *n = (socklen_t)all;
    return 0;
}
int getsockname(int fd, struct sockaddr *a, socklen_t *n) { return name_of(fd, SOCK_NAME, a, n); }
int getpeername(int fd, struct sockaddr *a, socklen_t *n) { return name_of(fd, SOCK_PEER, a, n); }
/* One message or a piece of a stream, with descriptors. */
static ssize_t local_send(int fd, const void *b, size_t n, const int *fds, u32 nfds, int flags) {
    size_t done = 0;
    do {
        struct localmsg m = {(u8 *)(u64)b + done, n - done, (i32 *)(u64)fds, done ? 0 : nfds, flags & MSG_DONTWAIT ? LOCAL_NOWAIT : 0};
        i64 r = SC(local, LOCAL_SEND, fd, &m);
        if (r < 0) return done ? (ssize_t)done : ret(r);
        done += (size_t)r;
        if (!r) break;
    } while (done < n);
    return (ssize_t)done;
}
static ssize_t local_recv(int fd, void *b, size_t n, int *fds, u32 *nfds, int *flags) {
    struct localmsg m = {b, n, fds, nfds ? *nfds : 0, (*flags & MSG_DONTWAIT ? LOCAL_NOWAIT : 0) | (*flags & MSG_PEEK ? LOCAL_PEEK : 0)};
    i64 r = SC(local, LOCAL_RECV, fd, &m);
    if (nfds) *nfds = m.nfds;
    *flags = (m.flags & LOCAL_CUT ? MSG_TRUNC : 0) | (m.flags & LOCAL_FDS_LOST ? MSG_CTRUNC : 0);
    return ret(r);
}
ssize_t sendto(int fd, const void *b, size_t n, int flags, const struct sockaddr *a, socklen_t an) { struct k_sockaddr k; if (is_local(fd)) return local_send(fd, b, n, NULL, 0, flags); if (!a) return write(fd, b, n); return from_in(a, &k) ? ret(SC(sendto, fd, b, n, &k)) : -1; }
ssize_t recvfrom(int fd, void *b, size_t n, int flags, struct sockaddr *a, socklen_t *an) {
    struct k_sockaddr k = {0};
    if (is_local(fd)) { if (a && an) *an = 0; return local_recv(fd, b, n, NULL, NULL, &flags); }
    if (flags & MSG_DONTWAIT) { struct pollfd p = {fd, POLLIN, 0}; if (!poll(&p, 1, 0)) { errno = EAGAIN; return -1; } }
    if (flags & MSG_PEEK) { i64 r = SC(sockctl, fd, SOCK_PEEK, b, n, a ? &k : NULL); if (r >= 0) to_in(&k, a, an); return ret(r); }
    i64 r = a ? SC(recvfrom, fd, b, MIN(n, 65536), &k, FOREVER) : -EINVAL;
    if (r == -EINVAL) r = SC(read, fd, b, n); else if (r >= 0) to_in(&k, a, an);
    return ret(r);
}
ssize_t send(int fd, const void *b, size_t n, int flags) { return sendto(fd, b, n, flags, NULL, 0); }
ssize_t recv(int fd, void *b, size_t n, int flags) { return recvfrom(fd, b, n, flags, NULL, NULL); }
static size_t iov_size(const struct iovec *v, size_t n) { size_t s = 0; for (size_t i = 0; i < n; i++) s += v[i].iov_len; return s; }
static void iov_copy(const struct iovec *v, size_t n, u8 *flat, size_t size, bool out) { for (size_t i = 0; i < n && size; i++) { size_t c = MIN(size, v[i].iov_len); if (out) memcpy(v[i].iov_base, flat, c); else memcpy(flat, v[i].iov_base, c); flat += c; size -= c; } }
ssize_t sendmsg(int fd, const struct msghdr *m, int flags) {
    int fds[LOCAL_FDS];
    u32 nfds = 0;
    size_t n = iov_size(m->msg_iov, m->msg_iovlen);
    bool local = is_local(fd);
    for (struct cmsghdr *c = m->msg_control ? CMSG_FIRSTHDR(m) : NULL; c; c = CMSG_NXTHDR(m, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS || !local || c->cmsg_len < CMSG_LEN(0)) { errno = EINVAL; return -1; }
        u32 k = (u32)((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
        if (k > LOCAL_FDS - nfds) { errno = EINVAL; return -1; }
        memcpy(fds + nfds, CMSG_DATA(c), k * sizeof(int));
        nfds += k;
    }
    u8 *flat = m->msg_iovlen == 1 ? m->msg_iov->iov_base : malloc(n + 1);
    if (!flat && n) { errno = ENOMEM; return -1; }
    if (m->msg_iovlen != 1) iov_copy(m->msg_iov, m->msg_iovlen, flat, n, false);
    ssize_t r = local ? local_send(fd, flat, n, fds, nfds, flags) : sendto(fd, flat, n, flags, m->msg_name, m->msg_namelen);
    if (m->msg_iovlen != 1) { int e = errno; free(flat); errno = e; }
    return r;
}
ssize_t recvmsg(int fd, struct msghdr *m, int flags) {
    int fds[LOCAL_FDS];
    size_t n = MIN(iov_size(m->msg_iov, m->msg_iovlen), LOCAL_MAX), space = m->msg_control ? m->msg_controllen : 0;
    u32 nfds = space > CMSG_LEN(0) ? (u32)MIN((space - CMSG_LEN(0)) / sizeof(int), (size_t)LOCAL_FDS) : 0;
    u8 *flat = m->msg_iovlen == 1 ? m->msg_iov->iov_base : malloc(n + 1);
    if (!flat && n) { errno = ENOMEM; return -1; }
    bool local = is_local(fd);
    ssize_t r = local ? local_recv(fd, flat, n, fds, &nfds, &flags) : recvfrom(fd, flat, n, flags, m->msg_name, m->msg_name ? &m->msg_namelen : NULL);
    if (m->msg_iovlen != 1) { int e = errno; if (r > 0) iov_copy(m->msg_iov, m->msg_iovlen, flat, (size_t)r, true); free(flat); errno = e; }
    if (r < 0) return r;
    m->msg_flags = local ? flags : 0;
    m->msg_controllen = 0;
    if (local) m->msg_namelen = 0;
    if (local && nfds) {
        struct cmsghdr c = {CMSG_LEN(nfds * sizeof(int)), SOL_SOCKET, SCM_RIGHTS};
        memcpy(m->msg_control, &c, sizeof c);
        memcpy(CMSG_DATA(m->msg_control), fds, nfds * sizeof(int));
        m->msg_controllen = MIN(CMSG_SPACE(nfds * sizeof(int)), space);
    }
    return r;
}
ssize_t readv(int fd, const struct iovec *v, int n) { /* in one call, so that a message is not torn apart */
    size_t all = iov_size(v, (size_t)n);
    if (n == 1) return read(fd, v->iov_base, all);
    u8 *b = malloc(all + 1);
    if (!b) { errno = ENOMEM; return -1; }
    ssize_t r = read(fd, b, all);
    if (r > 0) iov_copy(v, (size_t)n, b, (size_t)r, true);
    free(b);
    return r;
}
ssize_t writev(int fd, const struct iovec *v, int n) {
    size_t all = iov_size(v, (size_t)n);
    if (n == 1) return write(fd, v->iov_base, all);
    u8 *b = malloc(all + 1);
    if (!b) { errno = ENOMEM; return -1; }
    iov_copy(v, (size_t)n, b, all, false);
    ssize_t r = write(fd, b, all);
    free(b);
    return r;
}
static int option_bit(int level, int name) {
    if (level == IPPROTO_TCP) return name == TCP_NODELAY ? NODELAY : 0;
    return level != SOL_SOCKET ? 0 : name == SO_REUSEADDR ? SOCK_REUSE : name == SO_KEEPALIVE ? KEEPALIVE : name == SO_BROADCAST ? BROADCAST : name == SO_REUSEPORT ? SOCK_SHARE : 0;
}
static bool is_wait(int level, int name) { return level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO); }
static bool is_room(int level, int name) { return level == SOL_SOCKET && (name == SO_RCVBUF || name == SO_SNDBUF); }
static int own_address(struct in_addr a) { /* is that this computer? */
    struct netinfo i;
    u32 ip = ntohl(a.s_addr);
    return !ip || ip >> 24 == 127 || (!SC(netinfo, &i) && i.ip == ip);
}
static int ip_shift(int name) { return name == IP_TTL ? 0 : name == IP_TOS ? 8 : name == IP_MULTICAST_TTL ? 16 : name == IP_MULTICAST_LOOP ? 24 : -1; } /* in SOCK_IP */
static int set_ip(int fd, int name, const void *v, socklen_t n) {
    if (name == IP_ADD_MEMBERSHIP || name == IP_DROP_MEMBERSHIP || name == IP_MULTICAST_IF) {
        const struct ip_mreq *m = v;
        bool which = name == IP_MULTICAST_IF;
        if (n < (which ? sizeof(struct in_addr) : sizeof *m)) { errno = EINVAL; return -1; }
        if (!own_address(which && n < sizeof *m ? m->imr_multiaddr : m->imr_interface)) { errno = which ? EADDRNOTAVAIL : ENODEV; return -1; }
        return which ? (CALL(sockctl, fd, SOCK_IP) < 0 ? -1 : 0) : CALL(sockctl, fd, name == IP_ADD_MEMBERSHIP ? SOCK_JOIN : SOCK_LEAVE, ntohl(m->imr_multiaddr.s_addr));
    }
    int at = ip_shift(name), x = !n ? 0 : n < sizeof(int) ? *(const u8 *)v : *(const int *)v; /* a byte is as good as a number */
    if (at < 0) { errno = ENOPROTOOPT; return -1; }
    if (at == 24) x = !!x;
    if (x == -1 && (!at || at == 16)) x = SOCK_IP_DEFAULT >> at & 255;
    if (!n || x < 0 || x > 255 || (!at && !x)) { errno = EINVAL; return -1; }
    i64 how = SC(sockctl, fd, SOCK_IP);
    return how < 0 ? (int)ret(how) : CALL(sockctl, fd, SOCK_SETIP, ((u32)how & ~(255u << at)) | (u32)x << at);
}
static int get_ip(int fd, int name, void *v, socklen_t *n) {
    int at = ip_shift(name);
    if (at < 0 && name != IP_MULTICAST_IF) { errno = ENOPROTOOPT; return -1; }
    if (!*n) { errno = EINVAL; return -1; }
    i64 how = SC(sockctl, fd, SOCK_IP);
    if (how < 0) return (int)ret(how);
    int x = at < 0 ? 0 : (int)(how >> at & 255);
    if (*n >= sizeof x) { memcpy(v, &x, sizeof x); *n = sizeof x; } else { *(u8 *)v = (u8)x; *n = 1; }
    return 0;
}
int setsockopt(int fd, int level, int name, const void *v, socklen_t n) {
    int bit = option_bit(level, name);
    if (level == IPPROTO_IP) return set_ip(fd, name, v, n);
    if (n >= sizeof(struct timeval) && is_wait(level, name)) {
        const struct timeval *t = v;
        if (t->tv_usec < 0 || t->tv_usec >= 1000000) { errno = EDOM; return -1; }
        i64 all = SC(sockctl, fd, SOCK_WAITS);
        u64 ms = t->tv_sec < 0 ? 1 : t->tv_sec > 2000000 ? 2000000000 : (u64)t->tv_sec * 1000 + (u64)(t->tv_usec + 999) / 1000;
        return all < 0 ? (int)ret(all) : CALL(sockctl, fd, SOCK_SETWAITS, name == SO_RCVTIMEO ? ((u64)all & ~0xFFFFFFFFull) | ms : ((u64)all & 0xFFFFFFFF) | ms << 32);
    }
    if (level == SOL_SOCKET && name == SO_LINGER && n >= sizeof(struct linger)) {
        const struct linger *l = v;
        if (l->l_onoff && l->l_linger < 0) { errno = EINVAL; return -1; }
        return CALL(sockctl, fd, SOCK_SETLINGER, l->l_onoff ? 1 + MIN(l->l_linger, 65535) : 0);
    }
    if (is_room(level, name) && n >= sizeof(int)) return CALL(sockctl, fd, SOCK_KIND) < 0 ? -1 : 0;
    if (bit && n >= sizeof(int)) { i64 all = SC(sockctl, fd, SOCK_OPTIONS); return all < 0 ? (int)ret(all) : CALL(sockctl, fd, SOCK_SETOPTIONS, *(const int *)v ? all | bit : all & ~bit); }
    errno = ENOPROTOOPT;
    return -1;
}
int getsockopt(int fd, int level, int name, void *v, socklen_t *n) {
    int bit = option_bit(level, name);
    if (level == IPPROTO_IP) return get_ip(fd, name, v, n);
    if (level == SOL_SOCKET && name == SO_PEERCRED && *n >= sizeof(struct ucred)) { *n = sizeof(struct ucred); return CALL(local, LOCAL_PEER, fd, v); }
    if (is_wait(level, name) && *n >= sizeof(struct timeval)) {
        i64 all = SC(sockctl, fd, SOCK_WAITS);
        u64 ms = name == SO_RCVTIMEO ? (u64)all & 0xFFFFFFFF : (u64)all >> 32;
        if (all < 0) return (int)ret(all);
        *(struct timeval *)v = (struct timeval){(time_t)(ms / 1000), (suseconds_t)(ms % 1000 * 1000)};
        *n = sizeof(struct timeval);
        return 0;
    }
    if (level == SOL_SOCKET && name == SO_LINGER && *n >= sizeof(struct linger)) {
        int l = CALL(sockctl, fd, SOCK_LINGER);
        if (l < 0) return -1;
        *(struct linger *)v = (struct linger){l > 0, MAX(l - 1, 0)};
        *n = sizeof(struct linger);
        return 0;
    }
    if (is_room(level, name) && *n >= sizeof(int)) { if (CALL(sockctl, fd, SOCK_KIND) < 0) return -1; *(int *)v = SOCK_ROOM; *n = sizeof(int); return 0; }
    if (*n >= sizeof(int) && (bit || (level == SOL_SOCKET && (name == SO_ERROR || name == SO_TYPE)))) {
        i64 r = SC(sockctl, fd, bit ? SOCK_OPTIONS : name == SO_TYPE ? SOCK_KIND : SOCK_ERROR);
        if (r < 0 && (name != SO_ERROR || r == -EBADF || r == -ENOTSOCK)) return (int)ret(r);
        *(int *)v = bit ? (r & bit) != 0 : (int)(r < 0 ? -r : r);
        *n = sizeof(int);
        return 0;
    }
    errno = ENOPROTOOPT;
    return -1;
}
int inet_aton(const char *s, struct in_addr *a) { u32 ip; if (!ip_parse(s, &ip)) return 0; a->s_addr = htonl(ip); return 1; }
in_addr_t inet_addr(const char *s) { struct in_addr a; return inet_aton(s, &a) ? a.s_addr : INADDR_NONE; }
char *inet_ntoa(struct in_addr a) { static char s[INET_ADDRSTRLEN]; ip_str(s, ntohl(a.s_addr)); return s; }
static bool dotted(const char *s, u8 *o) { /* exactly four numbers without needless zeros */
    for (int i = 0; i < 4; i++) {
        int v = 0, n = 0;
        for (; isdigit((u8)*s) && n < 4; n++) v = v * 10 + *s++ - '0';
        if (!n || v > 255 || (n > 1 && s[-n] == '0') || *s++ != (i < 3 ? '.' : 0)) return false;
        o[i] = (u8)v;
    }
    return true;
}
static bool colons(const char *s, u8 *o) {
    u8 b[16] = {0};
    int n = 0, gap = -1;
    if (*s == ':' && *++s != ':') return false;
    while (*s) {
        if (*s == ':') { if (gap >= 0) return false; gap = n; s++; continue; } /* the second one of :: */
        if (n > 14) return false;
        if (n <= 12 && strchr(s, '.') && !strchr(s, ':')) { if (!dotted(s, b + n)) return false; n += 4; break; }
        u32 v = 0;
        int k = 0;
        for (; k < 5 && (isdigit((u8)*s) || ((*s | 32) >= 'a' && (*s | 32) <= 'f')); k++, s++) v = v << 4 | (u32)(isdigit((u8)*s) ? *s - '0' : (*s | 32) - 'a' + 10);
        if (!k || k > 4 || (*s && *s != ':')) return false;
        b[n++] = (u8)(v >> 8); b[n++] = (u8)v;
        if (*s && !*++s) return false;
    }
    if (gap < 0 ? n != 16 : n > 14) return false;
    if (gap >= 0) { memmove(b + 16 - (n - gap), b + gap, (size_t)(n - gap)); memset(b + gap, 0, (size_t)(16 - n)); }
    memcpy(o, b, 16);
    return true;
}
int inet_pton(int family, const char *s, void *to) { u8 o[4]; if (family == AF_INET6) return colons(s, to); if (family != AF_INET) { errno = EAFNOSUPPORT; return -1; } if (!dotted(s, o)) return 0; memcpy(to, o, 4); return 1; }
const char *inet_ntop(int family, const void *a, char *s, socklen_t n) {
    char t[INET6_ADDRSTRLEN];
    if (family == AF_INET) ip_str(t, ntohl(((const struct in_addr *)a)->s_addr));
    else if (family == AF_INET6) { /* as RFC 5952 wants it: the longest row of zeros becomes :: */
        const u8 *b = a;
        int at = -1, len = 1, k = 0;
        for (int i = 0, run = 0; i < 8; i++) { run = b[2 * i] | b[2 * i + 1] ? 0 : run + 1; if (run > len) { len = run; at = i - run + 1; } }
        bool v4 = !at && (len == 6 || (len == 5 && b[10] == 255 && b[11] == 255));
        for (int i = 0; i < 8; i++) {
            if (i == at) { k += snprintf(t + k, sizeof t - (size_t)k, "::"); i += len - 1; continue; }
            if (v4 && i == 6) { ip_str(t + k, (u32)b[12] << 24 | (u32)b[13] << 16 | (u32)b[14] << 8 | b[15]); break; }
            k += snprintf(t + k, sizeof t - (size_t)k, "%x%s", b[2 * i] << 8 | b[2 * i + 1], i == 7 || i + 1 == at ? "" : ":");
        }
    } else { errno = EAFNOSUPPORT; return NULL; }
    if (strlcpy(s, t, n) >= n) { errno = ENOSPC; return NULL; }
    return s;
}
const struct in6_addr in6addr_any = IN6ADDR_ANY_INIT, in6addr_loopback = IN6ADDR_LOOPBACK_INIT;
int getaddrinfo(const char *host, const char *service, const struct addrinfo *want, struct addrinfo **out) {
    static const struct { const char *name; int port; } known[] = {{"http", 80}, {"https", 443}, {"ftp", 21}, {"ssh", 22}, {"domain", 53}, {"smtp", 25}, {"ntp", 123}};
    struct { struct addrinfo a; struct sockaddr_in s; char name[256]; } *r;
    u32 ip = want && want->ai_flags & AI_PASSIVE ? INADDR_ANY : INADDR_LOOPBACK;
    char *end = (char *)"";
    long port = service ? strtol(service, &end, 10) : 0;
    if (want && want->ai_family != AF_UNSPEC && want->ai_family != AF_INET) return EAI_FAMILY;
    if (*end) { port = -1; for (int i = 0; i < (int)ARRAY_LEN(known); i++) if (!strcmp(service, known[i].name)) port = known[i].port; if (port < 0) return EAI_SERVICE; }
    if (host) { int e = want && want->ai_flags & AI_NUMERICHOST ? ip_parse(host, &ip) ? 0 : -ENOENT : net_resolve(host, &ip); if (e < 0) return e == -ETIMEDOUT || e == -ENETUNREACH ? EAI_AGAIN : EAI_NONAME; }
    if (!(r = calloc(1, sizeof *r))) return EAI_MEMORY;
    r->s = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons((u16)port), .sin_addr = {htonl(ip)}};
    r->a = (struct addrinfo){.ai_family = AF_INET, .ai_socktype = want && want->ai_socktype ? want->ai_socktype : SOCK_STREAM, .ai_protocol = want ? want->ai_protocol : 0, .ai_addrlen = sizeof r->s, .ai_addr = (struct sockaddr *)&r->s};
    if (host && want && want->ai_flags & AI_CANONNAME) { strlcpy(r->name, host, sizeof r->name); r->a.ai_canonname = r->name; }
    *out = &r->a;
    return 0;
}
void freeaddrinfo(struct addrinfo *a) { free(a); }
const char *gai_strerror(int e) { return e == EAI_NONAME ? "there is no computer with this name" : e == EAI_AGAIN ? "no answer about this name" : e == EAI_SERVICE ? "unknown service" : e == EAI_FAMILY ? "only IPv4 is supported" : e == EAI_MEMORY ? "out of memory" : e == EAI_OVERFLOW ? "there is not enough room for the name" : "the name could not be looked up"; }
int h_errno;
static char *no_others[1];
static struct hostent *host_is(int e, const char *name, u32 ip) {
    static struct in_addr a;
    static char *list[2] = {(char *)&a, NULL}, text[256];
    static struct hostent h = {text, no_others, AF_INET, 4, list};
    if (e < 0) { h_errno = e == -ETIMEDOUT || e == -ENETUNREACH ? TRY_AGAIN : HOST_NOT_FOUND; return NULL; }
    a.s_addr = htonl(ip);
    strlcpy(text, name, sizeof text);
    return &h;
}
struct hostent *gethostbyname(const char *name) { u32 ip = 0; int e = net_resolve(name, &ip); return host_is(e, name, ip); }
struct hostent *gethostbyaddr(const void *a, socklen_t n, int family) {
    char name[256];
    u32 ip;
    if (family != AF_INET || n < sizeof ip) { h_errno = NO_RECOVERY; return NULL; }
    memcpy(&ip, a, sizeof ip);
    ip = ntohl(ip);
    return host_is(net_name(ip, name, sizeof name), name, ip);
}
int getnameinfo(const struct sockaddr *a, socklen_t an, char *host, socklen_t hn, char *service, socklen_t sn, int flags) {
    struct sockaddr_in i;
    char name[256];
    if (an < sizeof i || a->sa_family != AF_INET) return EAI_FAMILY;
    memcpy(&i, a, sizeof i);
    if (host && hn) {
        u32 ip = ntohl(i.sin_addr.s_addr);
        if (flags & NI_NUMERICHOST || net_name(ip, name, sizeof name) < 0) { if (flags & NI_NAMEREQD) return EAI_NONAME; ip_str(name, ip); }
        if (strlcpy(host, name, hn) >= hn) return EAI_OVERFLOW;
    }
    return service && sn && snprintf(service, sn, "%u", ntohs(i.sin_port)) >= (int)sn ? EAI_OVERFLOW : 0;
}
static struct protoent protocols[] = {{(char *)"ip", no_others, IPPROTO_IP}, {(char *)"icmp", no_others, IPPROTO_ICMP}, {(char *)"tcp", no_others, IPPROTO_TCP}, {(char *)"udp", no_others, IPPROTO_UDP}};
struct protoent *getprotobyname(const char *name) { for (size_t i = 0; i < ARRAY_LEN(protocols); i++) if (!strcmp(protocols[i].p_name, name)) return &protocols[i]; return NULL; }
unsigned if_nametoindex(const char *name) { struct netinfo n; if (!SC(netinfo, &n) && !strcmp(n.name, name)) return 1; errno = ENODEV; return 0; }
char *if_indextoname(unsigned index, char *name) { struct netinfo n; if (index != 1 || SC(netinfo, &n)) { errno = ENXIO; return NULL; } strlcpy(name, n.name, IF_NAMESIZE); return name; }
int getifaddrs(struct ifaddrs **list) {
    struct netinfo n;
    struct card { struct ifaddrs i; struct sockaddr_in a[3]; char name[IF_NAMESIZE]; } *c;
    *list = NULL;
    if (SC(netinfo, &n)) return 0;
    if (!(c = calloc(1, sizeof *c))) { errno = ENOMEM; return -1; }
    strlcpy(c->name, n.name, sizeof c->name);
    c->i.ifa_name = c->name;
    c->i.ifa_flags = IFF_UP | IFF_BROADCAST | (n.up ? IFF_RUNNING : 0);
    if (n.configured) {
        u32 ip[3] = {n.ip, n.mask, n.ip | ~n.mask};
        for (int i = 0; i < 3; i++) c->a[i] = (struct sockaddr_in){.sin_family = AF_INET, .sin_addr = {htonl(ip[i])}};
        c->i.ifa_addr = (struct sockaddr *)&c->a[0]; c->i.ifa_netmask = (struct sockaddr *)&c->a[1]; c->i.ifa_broadaddr = (struct sockaddr *)&c->a[2];
    }
    *list = &c->i;
    return 0;
}
void freeifaddrs(struct ifaddrs *list) { free(list); }
struct protoent *getprotobynumber(int n) { for (size_t i = 0; i < ARRAY_LEN(protocols); i++) if (protocols[i].p_proto == n) return &protocols[i]; return NULL; }
