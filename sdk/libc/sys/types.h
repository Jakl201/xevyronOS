#pragma once
#include <stddef.h>
#include <stdint.h>
typedef long ssize_t, off_t, time_t, blkcnt_t, suseconds_t;
typedef int pid_t;
struct timeval { time_t tv_sec; suseconds_t tv_usec; }; /* here, because many programs expect it without <sys/time.h> */
typedef unsigned uid_t, gid_t, mode_t, useconds_t, dev_t, nlink_t, id_t;
typedef unsigned long ino_t;
typedef long blksize_t;
