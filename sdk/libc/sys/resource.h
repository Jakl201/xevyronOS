#pragma once
#include <sys/types.h>
#include <sys/time.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned long rlim_t;
#define RLIM_INFINITY (~0ul)
#define RLIMIT_STACK 3
#define RLIMIT_CORE 4
#define RLIMIT_NOFILE 7
struct rlimit { rlim_t rlim_cur, rlim_max; };
#define RUSAGE_SELF 0
struct rusage {
    struct timeval ru_utime, ru_stime; /* what this process has computed is all in ru_utime */
    long ru_maxrss;                    /* KiB, what it has now */
    long ru_ixrss, ru_idrss, ru_isrss, ru_minflt, ru_majflt, ru_nswap, ru_inblock, ru_oublock, ru_msgsnd, ru_msgrcv, ru_nsignals, ru_nvcsw, ru_nivcsw; /* not counted: 0 */
};
int getrlimit(int what, struct rlimit *r), setrlimit(int what, const struct rlimit *r); /* the limits are fixed: setting another one is EPERM */
int getrusage(int who, struct rusage *u);
int getprusage(pid_t process, struct rusage *u); /* of this system: the same about another process; ESRCH if there is none */
#ifdef __cplusplus
}
#endif
