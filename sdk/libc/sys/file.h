/* Locks on whole files. They hold back only those who ask for one, and belong to the open file: with a second open() a program can lock itself out. */
#pragma once
#include <sys/posix.h>
#ifdef __cplusplus
extern "C" {
#endif
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4 /* EWOULDBLOCK instead of waiting */
#define LOCK_UN 8
int flock(int fd, int how);
#ifdef __cplusplus
}
#endif
