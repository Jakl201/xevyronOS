/* A program can send signals to itself with raise(), and handle its own faults: SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGTRAP reach the thread
 * that caused them, with SA_SIGINFO also the address and the registers, which the handler may change. The system does not interrupt programs:
 * ^C and kill() end them at once, and writing into a closed pipe is an error (EPIPE), not a signal. */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int sig_atomic_t;
typedef void (*sighandler_t)(int);
typedef unsigned long sigset_t;
#define SIGHUP 1
#define SIGINT 2
#define SIGQUIT 3
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGBUS 7
#define SIGFPE 8
#define SIGKILL 9
#define SIGUSR1 10
#define SIGSEGV 11
#define SIGUSR2 12
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15
#define SIGCHLD 17
#define SIGCONT 18
#define SIGSTOP 19
#define SIGTSTP 20
#define SIGWINCH 28
#define NSIG 32
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)
#define SA_SIGINFO 4
#define SA_ONSTACK 0x08000000
#define SA_RESTART 0x10000000
#define SA_NODEFER 0x40000000
#define SA_RESETHAND 0x80000000
#define SIG_BLOCK 0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2
union sigval { int sival_int; void *sival_ptr; };
typedef struct { int si_signo, si_errno, si_code; int si_pid; unsigned si_uid; int si_status; void *si_addr; union sigval si_value; } siginfo_t;
#define SI_USER 0
#define ILL_ILLOPN 2
#define FPE_INTDIV 1
#define FPE_INTOVF 2 /* the processor does not report it */
#define FPE_FLTINV 7
#define SEGV_MAPERR 1
#define SEGV_ACCERR 2
#define BUS_ADRALN 1
#define TRAP_BRKPT 1
struct sigaction { union { sighandler_t sa_handler; void (*sa_sigaction)(int, siginfo_t *, void *); }; sigset_t sa_mask; int sa_flags; };
typedef struct { void *ss_sp; int ss_flags; size_t ss_size; } stack_t;
#define SS_ONSTACK 1
#define SS_DISABLE 2
#define MINSIGSTKSZ 4096
#define SIGSTKSZ 16384
/* What the third argument of sa_sigaction points to. The registers have the names and the order they have on Linux. */
enum { REG_R8, REG_R9, REG_R10, REG_R11, REG_R12, REG_R13, REG_R14, REG_R15, REG_RDI, REG_RSI, REG_RBP, REG_RBX, REG_RDX, REG_RAX, REG_RCX, REG_RSP, REG_RIP, REG_EFL, REG_CSGSFS, REG_ERR, REG_TRAPNO, REG_OLDMASK, REG_CR2, NGREG };
typedef long long greg_t;
struct _libc_fpstate { unsigned short cwd, swd, ftw, fop; unsigned long rip, rdp; unsigned mxcsr, mxcr_mask; unsigned _st[32], _xmm[64], _rest[24]; }; /* as FXSAVE writes it */
typedef struct { greg_t gregs[NGREG]; struct _libc_fpstate *fpregs; } mcontext_t;
typedef struct ucontext_t { unsigned long uc_flags; struct ucontext_t *uc_link; stack_t uc_stack; mcontext_t uc_mcontext; sigset_t uc_sigmask; } ucontext_t;
int sigaltstack(const stack_t *now, stack_t *before); /* of the calling thread. As long as it has one, all handlers for faults run there, also those without SA_ONSTACK */
int sigprocmask(int how, const sigset_t *now, sigset_t *before), pthread_sigmask(int how, const sigset_t *now, sigset_t *before); /* both: of the calling thread. A fault cannot wait: if it is blocked, the program ends */
sighandler_t signal(int sig, sighandler_t f);
int raise(int sig);
struct xev_pthread;
int pthread_kill(struct xev_pthread *t, int sig); /* only the calling thread; another one cannot be interrupted (ENOSYS). 0: is it still running? */
int sigaction(int sig, const struct sigaction *now, struct sigaction *before);
static inline int sigemptyset(sigset_t *s) { *s = 0; return 0; }
static inline int sigfillset(sigset_t *s) { *s = ~0ul; return 0; }
static inline int sigaddset(sigset_t *s, int n) { *s |= 1ul << n; return 0; }
static inline int sigdelset(sigset_t *s, int n) { *s &= ~(1ul << n); return 0; }
static inline int sigismember(const sigset_t *s, int n) { return *s >> n & 1; }
#ifndef XEV_H
#define XEV_SIGNAL_H
int kill(int pid, int sig); /* SIGSTOP, SIGCONT; all others end the process; 0: is it there? */
#endif
#ifdef __cplusplus
}
#endif
