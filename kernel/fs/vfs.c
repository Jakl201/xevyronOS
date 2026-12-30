/* Virtual filesystem: mounts, path resolution and open files. */
#include <vfs.h>
#include <irq.h>
#include <klog.h>

/* ---- mounts and paths ---- */
struct mount { char path[64]; size_t len; struct fs *fs; };
static struct mount mounts[24];
static int nmounts;
static u32 next_dev = 1;

int vfs_mount(const char *path, struct fs *fs) {
    if (nmounts == ARRAY_LEN(mounts)) return -ENOSPC;
    struct mount *m = &mounts[nmounts];
    strlcpy(m->path, path, sizeof m->path);
    m->len = strcmp(path, "/") ? strlen(path) : 0;
    m->fs = fs;
    fs->dev = next_dev++;
    nmounts++;
    klog("vfs: mounted %s on %s\n", fs->name, path);
    return 0;
}

/* Every call works like this: find the file system, then lock it. In between it may be unmounted; then it is still there, but gone. */
void fs_lock(struct fs *fs) { fs->users++; mutex_lock(&fs->lock); }
void fs_unlock(struct fs *fs) {
    bool last = false;
    if (fs->gone && fs->users == 1) {
        last = fs->root->refs == 1;
        for (struct inode *i = fs->cache; i; i = i->next) last &= i == fs->root;
    }
    mutex_unlock(&fs->lock);
    fs->users--;
    if (!last || fs->users) return;
    inode_put(fs->root);
    fs->ops->release(fs);
}
int vfs_unmount(struct fs *fs, bool force) {
    fs_lock(fs);
    int e = fs->gone ? -ENOENT : !force && fs->root->refs > 1 ? -EBUSY : 0;
    for (struct inode *i = fs->cache; i && !e && !force; i = i->next) if (i != fs->root) e = -EBUSY;
    if (!e) e = filemap_sync_locked(fs);
    if (!e && fs->ops->sync) e = fs->ops->sync(fs);
    if (force && !fs->gone) e = 0;
    if (!e) {
        for (int i = 0; i < nmounts; i++) if (mounts[i].fs == fs) {
            klog("vfs: unmounted %s\n", mounts[i].path);
            memmove(&mounts[i], &mounts[i + 1], (size_t)(--nmounts - i) * sizeof *mounts);
            break;
        }
        fs->gone = true;
    }
    fs_unlock(fs);
    return e;
}

int vfs_canon(char *out, const char *cwd, const char *path) {
    size_t n = 0;
    const char *parts[2] = {path[0] == '/' ? "" : cwd, path};
    out[0] = 0;
    for (int k = 0; k < 2; k++) {
        const char *p = parts[k];
        while (*p) {
            while (*p == '/') p++;
            size_t l = 0;
            while (p[l] && p[l] != '/') l++;
            if (!l) break;
            if (l == 2 && p[0] == '.' && p[1] == '.') { while (n && out[--n] != '/') {} out[n] = 0; }
            else if (!(l == 1 && p[0] == '.')) {
                if (l > NAME_MAX || n + l + 2 > PATH_MAX) return -ENAMETOOLONG;
                out[n++] = '/';
                memcpy(out + n, p, l);
                n += l;
                out[n] = 0;
            }
            p += l;
        }
    }
    if (!n) strlcpy(out, "/", PATH_MAX);
    return 0;
}

/* ---- who may do what ---- */
static bool may(const struct inode *i, u32 want) {
    const struct proc *p = self();
    if (is_system()) return !(want & S_IX) || i->type == FT_DIR || i->own.mode & 0111;
    u32 m = i->own.mode;
    if (i->own.uid == p->cred.uid) m >>= 6;
    else if (i->own.gid == p->cred.gid || (i->own.gid == GID_ADMIN && p->cred.caps & CAP_ADMIN)) m >>= 3;
    return (m & want) == want;
}
static bool may_remove(const struct inode *dir, const struct inode *i) { return !(dir->own.mode & S_STICKY) || is_system() || i->own.uid == self()->cred.uid || dir->own.uid == self()->cred.uid; }
/* What is new belongs to whoever makes it. What the system makes in the folder of a user belongs to that user. */
static struct owner new_owner(const struct inode *dir, u32 mode) {
    const struct proc *p = self();
    return p && p->cred.uid ? (struct owner){p->cred.uid, p->cred.gid, mode} : (struct owner){dir->own.uid, dir->own.gid, mode};
}
/* With DENY_OUTSIDE: its own pictures and texts, what is the same in every computer, how everything looks, and devices that give away nothing. The microphone and the cameras have words of their own, DENY_MICROPHONE and DENY_CAMERA. */
static bool within(const struct proc *p, const char *path, bool write) {
    static const char *const devices[] = {"null", "zero", "random", "urandom", "audio", "microphone", "camera0", "camera1", "camera2", "camera3"};
    size_t g = strlen(p->ground), h = strlen(p->cred.home);
    if (!strncmp(path, "/dev/", 5)) { for (int i = 0; i < (int)ARRAY_LEN(devices); i++) if (!strcmp(path + 5, devices[i])) return true; return false; }
    if (write) return false;
    if (g && strcmp(p->ground, p->cred.home) && !strncmp(path, p->ground, g) && (path[g] == '/' || !path[g])) return true;
    return !strncmp(path, "/sys/", 5) || !strcmp(path, "/etc/xevyron.conf") || (h && !strncmp(path, p->cred.home, h) && !strcmp(path + h, "/.config/xevyron.conf"));
}
/* A folder on the way from the home to the own one of a program without the files of the user: that it is there is no secret, but what else is in it. */
static bool above(const struct proc *p, const char *path) {
    size_t n = strlen(path), h = strlen(p->cred.home);
    return p->cred.deny & DENY_FILES && !(p->cred.deny & DENY_OUTSIDE) && n > h && !strncmp(path, p->cred.home, h) && !strncmp(p->confine, path, n) && p->confine[n] == '/';
}
/* /home stands for the home folder of the user. Programs that have not asked for the files of the user only get at their own folder there. */
static int real_path(char *out, const char *path, bool write) {
    const struct proc *p = self();
    if (!p) { strlcpy(out, path, PATH_MAX); return 0; }
    bool home = *p->cred.home && !strncmp(path, "/home", 5) && (path[5] == '/' || !path[5]);
    if (home && strlen(p->cred.home) + strlen(path + 5) >= PATH_MAX) return -ENAMETOOLONG;
    strlcpy(out, home ? p->cred.home : path, PATH_MAX);
    if (home) strlcat(out, path + 5, PATH_MAX);
    if (p->cred.deny & DENY_OUTSIDE) return within(p, out, write) ? 0 : -EACCES;
    if (!(p->cred.deny & DENY_FILES) || (strncmp(out, "/users/", 7) && strncmp(out, "/volumes/", 9))) return 0;
    size_t n = strlen(p->confine), h = strlen(p->cred.home), g = strlen(p->ground);
    if (n && !strncmp(out, p->confine, n) && (out[n] == '/' || !out[n])) return 0;
    if (*p->granted && !strcmp(out, p->granted)) return 0;
    if (!write && g && !strncmp(out, p->ground, g) && (out[g] == '/' || !out[g])) return 0; /* its own pictures and texts */
    if (!write && !strncmp(out, p->cred.home, h) && (!out[h] || !strcmp(out + h, "/.config/xevyron.conf"))) return 0; /* how everything looks */
    return !write && above(p, out) ? 0 : -EACCES;
}

/* Find the filesystem responsible for an absolute path; *rest = remainder without leading slash. */
static struct fs *fs_for(const char *path, const char **rest) {
    struct mount *best = NULL;
    for (int i = 0; i < nmounts; i++) {
        struct mount *m = &mounts[i];
        if (!strncmp(path, m->path, m->len) && (path[m->len] == '/' || !path[m->len]) && (!best || m->len > best->len)) best = m;
    }
    if (!best) return NULL;
    *rest = path + best->len;
    while (**rest == '/') (*rest)++;
    return best->fs;
}

/* Walk to an inode (referenced). With `last` set, stop at the parent and return the final name. */
static int walk(struct fs *fs, const char *rest, struct inode **out, const char **last) {
    struct inode *i = fs->root;
    if (fs->gone) return -ENOENT;
    inode_ref(i);
    while (*rest) {
        char name[NAME_MAX + 1];
        size_t l = 0;
        while (rest[l] && rest[l] != '/') l++;
        if (i->type != FT_DIR) { inode_put(i); return -ENOTDIR; }
        if (fs->moving && i->ino == fs->moving) { inode_put(i); return -EINVAL; }
        if (!may(i, S_IX)) { inode_put(i); return -EACCES; }
        if (last && !rest[l]) { *last = rest; *out = i; return 0; }
        memcpy(name, rest, l);
        name[l] = 0;
        struct inode *n;
        int e = fs->ops->lookup(i, name, &n);
        inode_put(i);
        if (e) return e;
        i = n;
        rest += l;
        while (*rest == '/') rest++;
    }
    if (last) { inode_put(i); return -EBUSY; } /* operating on a mount root */
    *out = i;
    return 0;
}

struct inode *inode_get(struct fs *fs, u64 ino, bool *fresh) {
    for (struct inode *i = fs->cache; i; i = i->next) if (i->ino == ino) { i->refs++; *fresh = false; return i; }
    struct inode *i = kzalloc(sizeof *i);
    if (!i) return NULL;
    i->fs = fs;
    i->ino = ino;
    i->refs = 1;
    i->next = fs->cache;
    fs->cache = i;
    *fresh = true;
    return i;
}
void inode_ref(struct inode *i) { i->refs++; }
void inode_put(struct inode *i) {
    if (--i->refs) return;
    for (struct inode **pp = &i->fs->cache; *pp; pp = &(*pp)->next) if (*pp == i) { *pp = i->next; break; }
    if (i->fs->ops->evict) i->fs->ops->evict(i);
    kfree(i);
}

static void fill_stat(struct inode *i, struct stat *st) {
    *st = (struct stat){.ino = i->ino, .size = i->size, .blocks = ALIGN_UP(i->size, 512) / 512,
                        .mtime = i->mtime, .ctime = i->ctime, .type = i->type, .nlink = i->nlink, .dev = i->fs->dev,
                        .mode = i->own.mode, .uid = i->own.uid, .gid = i->own.gid};
}

/* All changes of the size go through here, because programs may have the file in their memory. */
static int resize(struct inode *i, u64 size) {
    u64 old = i->size;
    if (size < old) filemap_hide_locked(i, size); else filemap_grow_locked(i, old);
    int e = i->fs->ops->truncate(i, size);
    if (!e && size < old) filemap_cut_locked(i, size);
    return e;
}

/* ---- open files ---- */
struct file *file_new(u32 type, u32 flags, const struct file_ops *ops, void *priv) {
    struct file *f = kzalloc(sizeof *f);
    if (f) { f->refs = 1; f->type = type; f->flags = flags; f->ops = ops; f->priv = priv; }
    return f;
}
struct file *file_get(struct file *f) { f->refs++; return f; }

/* Locks hold back only those who ask for one. They belong to the open file, so everybody who has got a descriptor of it from somebody else has the same one. */
enum { SHARED = 1, ALONE = 2, AT_ONCE = 4, GIVE_BACK = 8 };
static struct waitq lock_q; /* one for all files: whoever is woken looks again */
static void unlock(struct file *f) {
    if (!f->lock) return;
    for (struct file **pp = &f->inode->locks; *pp; pp = &(*pp)->lnext) if (*pp == f) { *pp = f->lnext; break; }
    f->lock = 0;
    wq_wake_all(&lock_q);
}
static bool locked_out(struct file *f, u32 want) {
    for (struct file *g = f->inode->locks; g; g = g->lnext) if (g != f && (want == ALONE || g->lock == ALONE)) return true;
    return false;
}
int file_lock(struct file *f, u32 how) {
    u32 want = how & ~(u32)AT_ONCE;
    if (!f->inode || (want != SHARED && want != ALONE && want != GIVE_BACK)) return -EINVAL;
    unlock(f); /* also to change it: two that both wait for the other's one to go would wait for ever */
    if (want == GIVE_BACK) return 0;
    while (locked_out(f, want)) {
        int e = how & AT_ONCE ? -EAGAIN : wq_wait(&lock_q, FOREVER);
        if (e) return e;
    }
    unlock(f); /* another thread may have got one with the same descriptor */
    f->lock = want;
    f->lnext = f->inode->locks;
    f->inode->locks = f;
    return 0;
}

/* Locks on parts, as POSIX wants them. Those of one process never overlap, and what touches and is of the same kind is one. */
struct range { struct range *next; struct proc *who; u64 from, last; u32 how; };
#define RANGES_MAX 1024 /* of one process */
static struct range *in_the_way(const struct inode *i, const struct proc *p, u64 from, u64 last, u32 want) {
    for (struct range *r = i->ranges; r; r = r->next) if (r->who != p && r->from <= last && r->last >= from && (want == ALONE || r->how == ALONE)) return r;
    return NULL;
}
static void range_set(struct inode *i, struct proc *p, u64 from, u64 last, u32 how, struct range *spare[2]) { /* one of spare is used where a lock falls into two, the other one for the new one */
    for (struct range **pp = &i->ranges, *r; (r = *pp);) {
        bool same = r->how == how && (last == ~0ull || r->from <= last + 1) && (!from || r->last >= from - 1);
        if (r->who != p || (!same && (r->from > last || r->last < from))) { pp = &r->next; continue; }
        if (same) { from = MIN(from, r->from); last = MAX(last, r->last); }
        else if (r->from < from && r->last > last) {
            struct range *n = spare[0];
            spare[0] = NULL;
            *n = *r;
            n->from = last + 1;
            r->last = from - 1;
            r->next = n;
            p->nranges++;
            break; /* nothing else can be there */
        }
        else if (r->from < from) { r->last = from - 1; pp = &r->next; continue; }
        else if (r->last > last) { r->from = last + 1; pp = &r->next; continue; }
        *pp = r->next;
        kfree(r);
        p->nranges--;
    }
    if (how != GIVE_BACK) {
        struct range *n = spare[1];
        spare[1] = NULL;
        *n = (struct range){i->ranges, p, from, last, how};
        i->ranges = n;
        p->nranges++;
    }
    wq_wake_all(&lock_q);
}
void file_ranges_end(struct file *f, struct proc *p) { if (p->nranges && f->inode && f->inode->ranges) range_set(f->inode, p, 0, ~0ull, GIVE_BACK, NULL); }
static bool in_a_circle(const struct proc *me, const struct proc *p) { /* p waits for one that waits for one ... that waits for me */
    for (int n = 0; p && n < 64; n++) { if (p == me) return true; p = p->waits_for ? proc_find(p->waits_for) : NULL; }
    return false;
}
int file_range(struct file *f, struct filerange *k) {
    struct proc *p = current->proc;
    struct inode *i = f->inode;
    u32 want = k->how & ~(u32)(AT_ONCE | RANGE_ASK), mode = f->flags & O_ACCMODE;
    u64 last = k->size ? k->from + k->size - 1 : ~0ull;
    struct range *spare[2], *r;
    int e = 0;
    if (!i || f->type != FT_FILE || (want != SHARED && want != ALONE && want != GIVE_BACK)) return -EINVAL;
    if (last < k->from) return -EOVERFLOW;
    if (k->how & RANGE_ASK) {
        r = want == GIVE_BACK ? NULL : in_the_way(i, p, k->from, last, want);
        *k = r ? (struct filerange){r->from, r->last == ~0ull ? 0 : r->last - r->from + 1, r->how, r->who->pid} : (struct filerange){k->from, k->size, GIVE_BACK, 0};
        return 0;
    }
    if (want == (mode == O_RDONLY ? ALONE : mode == O_WRONLY ? SHARED : 0u)) return -EBADF;
    if (want != GIVE_BACK && p->nranges + 2 > RANGES_MAX) return -ENOLCK;
    spare[0] = kmalloc(sizeof *r);
    spare[1] = kmalloc(sizeof *r);
    if (!spare[0] || !spare[1]) e = -ENOMEM;
    while (!e && want != GIVE_BACK && (r = in_the_way(i, p, k->from, last, want))) {
        if (k->how & AT_ONCE) { e = -EAGAIN; break; }
        if (in_a_circle(p, r->who)) { e = -EDEADLK; break; }
        p->waits_for = r->who->pid;
        e = wq_wait(&lock_q, FOREVER);
        p->waits_for = 0;
    }
    if (!e) range_set(i, p, k->from, last, want, spare);
    kfree(spare[0]);
    kfree(spare[1]);
    return e;
}
i64 file_ready(struct file *f) {
    if (f->ops && f->ops->ready) return f->ops->ready(f);
    if (f->ops || !f->inode || f->type != FT_FILE) return -ENOTTY;
    return f->pos < f->inode->size ? (i64)(f->inode->size - f->pos) : 0;
}
struct file *file_reader(struct file *f) {
    struct file *r = file_new(FT_FILE, O_RDONLY, NULL, f->priv);
    if (!r) return NULL;
    fs_lock(f->inode->fs);
    r->inode = f->inode;
    inode_ref(r->inode);
    fs_unlock(f->inode->fs);
    return r;
}
void file_put(struct file *f) {
    if (--f->refs) { if (f->type == FT_LOCAL && f->flying == f->refs) local_only_flying(); return; }
    unlock(f);
    if (f->ops && f->ops->release) f->ops->release(f);
    if (f->inode) {
        struct fs *fs = f->inode->fs;
        fs_lock(fs);
        if ((f->flags & O_ACCMODE) != O_RDONLY) f->inode->writers--;
        inode_put(f->inode);
        fs_unlock(fs);
    }
    if (f->path) kfree(f->path);
    kfree(f);
}

int vfs_open(const char *given, u32 flags, struct file **out) {
    const char *rest, *name;
    char path[PATH_MAX];
    int e = real_path(path, given, (flags & O_ACCMODE) != O_RDONLY || flags & O_CREAT);
    if (!e && self() && above(self(), path)) e = -EACCES;
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *i = NULL;
    fs_lock(fs);
    e = walk(fs, rest, &i, NULL);
    bool made = false;
    if (!e && (flags & O_CREAT) && (flags & O_EXCL)) { inode_put(i); e = -EEXIST; }
    else if (e == -ENOENT && (flags & O_CREAT)) {
        struct inode *dir;
        e = walk(fs, rest, &dir, &name);
        if (!e) {
            struct owner o = new_owner(dir, 0644);
            e = !may(dir, S_IW | S_IX) ? -EACCES : fs->ops->create ? fs->ops->create(dir, name, FT_FILE, &o, &i) : -EROFS;
            made = !e;
            inode_put(dir);
        }
    }
    if (!e) {
        bool wr = (flags & O_ACCMODE) != O_RDONLY;
        u32 want = flags & O_EXEC_ ? S_IX : (flags & O_ACCMODE) == O_RDONLY ? S_IR : wr && (flags & O_ACCMODE) == O_WRONLY ? S_IW : S_IR | S_IW;
        if (i->type == FT_DIR && (wr || (flags & O_TRUNC))) e = -EISDIR;
        else if (!made && !may(i, want)) e = -EACCES;
        else if (i->type != FT_DIR && (flags & O_DIRECTORY)) e = -ENOTDIR;
        else if (wr && i->running) e = -ETXTBSY;
        else if ((flags & O_TRUNC) && wr && i->type == FT_FILE && i->size) e = resize(i, 0);
        if (!e && wr && i->own.mode & S_SETUID && i->type == FT_FILE) { struct owner o = i->own; o.mode &= ~(u32)S_SETUID; e = fs->ops->chown(i, &o); } /* it is not the same program any more */
        struct file *f = e ? NULL : file_new(i->type, flags, i->type == FT_CHAR ? i->dev : NULL, i->priv);
        if (!e && !f) e = -ENOMEM;
        if (!e && i->type == FT_DIR) { if (!(f->path = kstrdup(given))) { kfree(f); e = -ENOMEM; } }
        if (e) inode_put(i);
        else { f->inode = i; i->writers += wr; *out = f; }
    }
    fs_unlock(fs);
    if (!e && (*out)->inode->map && (flags & O_ACCMODE) != O_RDONLY) program_tidy();
    return e;
}

u64 file_until(const struct file *f, u32 ms) { return f->flags & O_NONBLOCK ? 0 : ms ? now_ns() + (u64)ms * 1000000 : FOREVER; }
int wait_until(struct waitq *q, u64 until) { int e = until ? wq_wait(q, until) : -EAGAIN; return e == -ETIMEDOUT ? -EAGAIN : e; }

/* At a place of its own, or where the descriptor stands: then `at` is &f->pos and moves on */
ssize_t file_read_at(struct file *f, void *buf, size_t n, u64 *at) {
    if ((f->flags & O_ACCMODE) == O_WRONLY) return -EBADF;
    if (f->ops && at != &f->pos) return -ESPIPE;
    if (f->ops) return f->ops->read ? f->ops->read(f, buf, n) : -EINVAL;
    if (f->type != FT_FILE) return -EISDIR;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    ssize_t r = fs->gone ? -EIO : fs->ops->read(f->inode, buf, n, *at);
    if (r > 0) { filemap_read_locked(f->inode, buf, (size_t)r, *at); *at += (u64)r; }
    fs_unlock(fs);
    return r;
}
ssize_t file_read(struct file *f, void *buf, size_t n) { return file_read_at(f, buf, n, &f->pos); }
ssize_t file_write_at(struct file *f, const void *buf, size_t n, u64 *at) {
    if ((f->flags & O_ACCMODE) == O_RDONLY) return -EBADF;
    if (f->ops && at != &f->pos) return -ESPIPE;
    if (f->ops) return f->ops->write ? f->ops->write(f, buf, n) : -EINVAL;
    if (f->type != FT_FILE) return -EISDIR;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    if (f->flags & O_APPEND && at == &f->pos) *at = f->inode->size;
    if (*at > f->inode->size) filemap_grow_locked(f->inode, f->inode->size);
    ssize_t r = fs->gone ? -EIO : fs->ops->write(f->inode, buf, n, *at);
    if (r > 0) { filemap_written_locked(f->inode, buf, (size_t)r, *at); *at += (u64)r; f->inode->mtime = realtime(); }
    fs_unlock(fs);
    return r;
}
ssize_t file_write(struct file *f, const void *buf, size_t n) { return file_write_at(f, buf, n, &f->pos); }
i64 file_seek(struct file *f, i64 off, int whence) {
    bool sized = f->ops && f->ops->size;
    if (!sized && (!f->inode || (f->type != FT_FILE && f->type != FT_DIR))) return -ESPIPE;
    i64 base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (i64)f->pos : whence == SEEK_END ? (i64)(sized ? f->ops->size(f) : f->inode->size) : -1;
    if (base < 0 || base + off < 0) return -EINVAL;
    f->pos = (u64)(base + off);
    return (i64)f->pos;
}
int file_stat(struct file *f, struct stat *st) {
    if (f->inode) fill_stat(f->inode, st);
    else *st = (struct stat){.type = f->type};
    return 0;
}
int file_readdir(struct file *f, struct dirent *d) {
    if (f->type != FT_DIR) return -ENOTDIR;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    int r = fs->gone ? -EIO : fs->ops->readdir(f->inode, &f->pos, d);
    fs_unlock(fs);
    return r;
}
int file_poll(struct file *f) { return f->ops && f->ops->poll ? f->ops->poll(f) : POLLIN | POLLOUT; }

/* ---- path operations ---- */
int vfs_stat(const char *given, struct stat *st) {
    const char *rest;
    char path[PATH_MAX];
    int e = real_path(path, given, false);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *i;
    fs_lock(fs);
    e = walk(fs, rest, &i, NULL);
    if (!e) { fill_stat(i, st); inode_put(i); }
    fs_unlock(fs);
    return e;
}
int vfs_mkdir(const char *given) {
    const char *rest, *name;
    char path[PATH_MAX];
    int e = real_path(path, given, true);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *dir, *i;
    fs_lock(fs);
    e = walk(fs, rest, &dir, &name);
    if (e == -EBUSY) e = -EEXIST;
    if (!e) {
        if (!fs->ops->lookup(dir, name, &i)) { inode_put(i); e = -EEXIST; }
        else if (!may(dir, S_IW | S_IX)) e = -EACCES;
        else {
            struct owner o = new_owner(dir, 0755);
            if (!(e = fs->ops->create ? fs->ops->create(dir, name, FT_DIR, &o, &i) : -EROFS)) inode_put(i);
        }
        inode_put(dir);
    }
    fs_unlock(fs);
    return e;
}
static int removable(struct inode *dir, const char *name, bool maybe) { /* maybe: it is fine when there is no such thing */
    struct inode *i;
    if (!may(dir, S_IW | S_IX)) return -EACCES;
    int e = dir->fs->ops->lookup(dir, name, &i);
    if (e) return e == -ENOENT && maybe ? 0 : e;
    if (!may_remove(dir, i)) e = -EPERM;
    inode_put(i);
    return e;
}
int vfs_unlink(const char *given, bool want_dir) {
    const char *rest, *name;
    char path[PATH_MAX];
    int e = real_path(path, given, true);
    if (e) return e;
    for (int m = 0; m < nmounts; m++) if (!strcmp(path, mounts[m].path)) return -EBUSY;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *dir;
    fs_lock(fs);
    e = walk(fs, rest, &dir, &name);
    if (!e) {
        if (!(e = removable(dir, name, false))) e = fs->ops->unlink ? fs->ops->unlink(dir, name, want_dir) : -EROFS;
        inode_put(dir);
    }
    fs_unlock(fs);
    program_tidy();
    return e;
}
int vfs_rename(const char *given, const char *given_to) {
    const char *r1, *r2, *n1, *n2;
    char *from = kmalloc(2 * PATH_MAX), *to = from + PATH_MAX;
    if (!from) return -ENOMEM;
    int e = real_path(from, given, true);
    if (!e) e = real_path(to, given_to, true);
    if (e) goto out;
    for (int m = 0; m < nmounts; m++) if (!strcmp(from, mounts[m].path) || !strcmp(to, mounts[m].path)) { e = -EBUSY; goto out; }
    struct fs *fs = fs_for(from, &r1);
    e = -ENOENT;
    if (!fs) goto out;
    e = -EXDEV;
    if (fs_for(to, &r2) != fs) goto out;
    size_t l = strlen(from);
    e = -EINVAL;
    if (!strncmp(from, to, l) && to[l] == '/') goto out; /* directory into itself */
    e = 0;
    if (!strcmp(from, to)) goto out;
    struct inode *d1, *d2;
    fs_lock(fs);
    e = walk(fs, r1, &d1, &n1);
    if (!e) {
        struct inode *s;
        char name[NAME_MAX + 1];
        strlcpy(name, n1, sizeof name);
        if (!(e = fs->ops->lookup(d1, name, &s))) { /* its path need not begin the same: some do not care about capital letters */
            if (s->type == FT_DIR) fs->moving = s->ino;
            e = walk(fs, r2, &d2, &n2);
            fs->moving = 0;
            inode_put(s);
        }
        if (!e) {
            if (!(e = removable(d1, n1, false)) && !(e = removable(d2, n2, true))) e = fs->ops->rename ? fs->ops->rename(d1, n1, d2, n2) : -EROFS;
            inode_put(d2);
        }
        inode_put(d1);
    }
    fs_unlock(fs);
    program_tidy();
out:
    kfree(from);
    return e;
}
int vfs_truncate(const char *given, u64 size) {
    const char *rest;
    char path[PATH_MAX];
    int e = real_path(path, given, true);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *i;
    fs_lock(fs);
    e = walk(fs, rest, &i, NULL);
    if (!e) { e = i->type != FT_FILE ? -EISDIR : !may(i, S_IW) ? -EACCES : i->running ? -ETXTBSY : resize(i, size); inode_put(i); }
    fs_unlock(fs);
    return e;
}
int file_truncate(struct file *f, u64 size) {
    if ((f->flags & O_ACCMODE) == O_RDONLY || f->ops || f->type != FT_FILE) return -EINVAL;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    int e = fs->gone ? -EIO : resize(f->inode, size);
    fs_unlock(fs);
    return e;
}
int vfs_statfs(const char *given, struct statfs *out) {
    const char *rest;
    char path[PATH_MAX];
    int e = real_path(path, given, false);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    memset(out, 0, sizeof *out);
    strlcpy(out->type, fs->name, sizeof out->type);
    fs_lock(fs);
    e = fs->ops->statfs ? fs->ops->statfs(fs, out) : 0;
    fs_unlock(fs);
    return e;
}
int vfs_sync(void) {
    int r = 0;
    for (int i = 0; i < nmounts; i++) {
        struct fs *fs = mounts[i].fs;
        if (!fs->ops->sync) continue;
        fs_lock(fs);
        int e = filemap_sync_locked(fs), s = fs->ops->sync(fs);
        if (s) e = s;
        fs_unlock(fs);
        if (e) r = e;
    }
    return r;
}
/* Only the owner decides who may use a file, and only the system gives it to somebody else. */
static int change_owner(struct inode *i, u32 uid, u32 gid, u32 mode) {
    struct owner o = {uid == ~0u ? i->own.uid : uid, gid == ~0u ? i->own.gid : gid, mode == ~0u ? i->own.mode : mode & 07777};
    if (!is_system() && (i->own.uid != self()->cred.uid || o.uid != i->own.uid || (o.gid != i->own.gid && o.gid != self()->cred.gid) || o.mode & S_SETUID)) return -EPERM;
    if (!i->fs->ops->chown) return -EROFS;
    if (uid != ~0u && mode == ~0u) o.mode &= ~(u32)S_SETUID;
    int e = i->fs->ops->chown(i, &o);
    if (!e) i->own = o;
    return e;
}
#define LAST_TIME 253402300799ll /* the end of the year 9999 */
static int change_time(struct inode *i, i64 t, bool now) { /* whoever may write can say "now", only the owner another time */
    if (!is_system() && i->own.uid != self()->cred.uid && !(now && may(i, S_IW))) return now ? -EACCES : -EPERM;
    return i->fs->ops->utime ? i->fs->ops->utime(i, t) : -EROFS;
}
int vfs_chown(const char *given, u32 uid, u32 gid, u32 mode) {
    const char *rest;
    char path[PATH_MAX];
    int e = real_path(path, given, true);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *i;
    fs_lock(fs);
    if (!(e = walk(fs, rest, &i, NULL))) {
        e = change_owner(i, uid, gid, mode);
        inode_put(i);
    }
    fs_unlock(fs);
    return e;
}
int vfs_utime(const char *given, i64 t, bool now) {
    const char *rest;
    char path[PATH_MAX];
    if (t < 0 || t > LAST_TIME) return -EINVAL;
    int e = real_path(path, given, true);
    if (e) return e;
    struct fs *fs = fs_for(path, &rest);
    if (!fs) return -ENOENT;
    struct inode *i;
    fs_lock(fs);
    if (!(e = walk(fs, rest, &i, NULL))) {
        e = change_time(i, t, now);
        inode_put(i);
    }
    fs_unlock(fs);
    return e;
}
/* The same for a file that is open, wherever its name is by now. */
static bool changeable(struct file *f) {
    char path[PATH_MAX];
    if (!f->inode || !f->inode->fs->ops) return false;
    if (!self()->confine[0]) return true;
    if (f->type != FT_DIR) return (f->flags & O_ACCMODE) != O_RDONLY; /* an application that got a file only for reading leaves it as it is */
    return !file_path(f, path) && !real_path(path, f->path, true); /* folders are never open for writing, so their place decides */
}
int file_chown(struct file *f, u32 uid, u32 gid, u32 mode) {
    if (!changeable(f)) return -EPERM;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    int e = fs->gone ? -EIO : change_owner(f->inode, uid, gid, mode);
    fs_unlock(fs);
    return e;
}
int file_utime(struct file *f, i64 t, bool now) {
    if (t < 0 || t > LAST_TIME) return -EINVAL;
    if (!changeable(f)) return -EPERM;
    struct fs *fs = f->inode->fs;
    fs_lock(fs);
    int e = fs->gone ? -EIO : change_time(f->inode, t, now);
    fs_unlock(fs);
    return e;
}
int file_path(struct file *f, char out[PATH_MAX]) {
    struct stat st;
    if (!f->path) return -ENOTDIR;
    int e = vfs_stat(f->path, &st);
    if (e) return e;
    if (st.ino != f->inode->ino || st.dev != f->inode->fs->dev) return -ENOENT; /* another one has its place */
    strlcpy(out, f->path, PATH_MAX);
    return 0;
}
#define LARGE_PROGRAM (4u << 20)
/* The beginning of a large program, which nobody can change from now on. NULL: it has to be read as a whole */
static struct filemap *show_program(struct file *f, u8 *page) {
    struct inode *i = f->inode;
    u64 at = 0;
    if (file_read_at(f, page, PAGE_SIZE, &at) != PAGE_SIZE || !elf_mappable(page, i->size)) return NULL;
    struct filemap *m = filemap_open(i);
    if (!m) return NULL;
    i->running++; /* first of all: from here on nobody can begin to write */
    bool ok = !i->writers;
    for (struct vma *v = m->vmas; v; v = v->mnext) if (v->shared && v->max & VMA_W) ok = false;
    if (ok && !filemap_flush(m, false)) return m; /* what was written before is not to be noticed later */
    i->running--;
    filemap_put(m);
    return NULL;
}
int vfs_program(const char *path, u8 **data, size_t *size, struct owner *own, struct filemap **map) {
    struct file *f;
    int e = vfs_open(path, O_RDONLY | O_EXEC_, &f);
    if (e) return e;
    if (f->type != FT_FILE) { file_put(f); return -EACCES; }
    *own = f->inode->own;
    size_t n = f->inode->size, got = 0;
    *map = NULL;
    if (n >= LARGE_PROGRAM && strncmp(path, "/volumes/", 9)) { /* a stick can be pulled out */
        if (!(*data = kmalloc(PAGE_SIZE))) { file_put(f); return -ENOMEM; }
        if ((*map = show_program(f, *data))) { *size = n; file_put(f); return 0; }
        kfree(*data);
    }
    u8 *buf = kmalloc(n + 1);
    if (!buf) { file_put(f); return -ENOMEM; }
    while (got < n) {
        ssize_t r = file_read(f, buf + got, n - got);
        if (r <= 0) { if (r < 0) e = (int)r; break; }
        got += (size_t)r;
    }
    file_put(f);
    if (e) { kfree(buf); return e; }
    buf[got] = 0;
    *data = buf;
    *size = got;
    return 0;
}
