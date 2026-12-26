#pragma once
#include <sys/posix.h>
#ifdef __cplusplus
extern "C" {
#endif
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_ACCMODE 3
#define O_CREAT 0x40
#define O_EXCL 0x80
#define O_NOCTTY 0
#define O_TRUNC 0x200
#define O_APPEND 0x400
#define O_NONBLOCK 0x800
#define O_SYNC 0x1000 /* write() comes back when it is on the disk */
#define O_DSYNC O_SYNC
#define O_DIRECTORY 0x10000
#define O_NOFOLLOW 0 /* there are no links */
#define O_CLOEXEC 0 /* is always so: besides 0, 1 and 2 other programs get only what posix_spawn() names and what fcntl(F_SETFD) allows */
#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define F_GETLK 5
#define F_SETLK 6
#define F_SETLKW 7
#define F_DUPFD_CLOEXEC 1030
#define F_DUPFD_RDONLY 1100 /* only here: a new descriptor for the same contents that can only read, also when it is mapped or given to another program */
#define F_RDLCK 0
#define F_WRLCK 1
#define F_UNLCK 2
struct flock { short l_type, l_whence; off_t l_start, l_len; pid_t l_pid; }; /* a lock on a part of a file. It belongs to the process and ends when that closes any descriptor of the file; for whole files see flock() in <sys/file.h> */
#define FD_CLOEXEC 1 /* every new descriptor has it. Without it posix_spawn() and exec() hand it on under the same number */
#define AT_FDCWD (-100)
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_REMOVEDIR 0x200
#define AT_SYMLINK_FOLLOW 0x400
#define AT_EACCESS 0x200
int open(const char *path, int flags, ...), creat(const char *path, mode_t mode), fcntl(int fd, int what, ...), openat(int dir, const char *path, int flags, ...);
#ifdef __cplusplus
}
#endif
