/* <signal.h>: signals a program sends to itself, and its own faults, which the kernel reports with SYS_fault. */
#define XEV_RAW
#include <xev.h>
#include <signal.h>
#define errno (*__errno())
int *__errno(void);
#define FAULTS (1ul << SIGSEGV | 1ul << SIGBUS | 1ul << SIGILL | 1ul << SIGFPE | 1ul << SIGTRAP)
#define NEVER (1ul << SIGKILL | 1ul << SIGSTOP)
static struct sigaction acts[NSIG];

/* What belongs to a thread is next to its thread pointer: struct tcb in xev.h */
enum { MASK, WAITING, ALT, ALT_SIZE };
#ifndef XEV_MODEL
static u64 *mine(void) { struct tcb *t; __asm__("movq %%fs:0, %0" : "=r"(t)); return t->spare; }
#else
static u64 *mine(void) { static u64 one[6]; return one; }
#endif
static bool handled(int sig) { return acts[sig].sa_handler != SIG_DFL && acts[sig].sa_handler != SIG_IGN; }
static void call(int sig, siginfo_t *i, ucontext_t *c) {
    struct sigaction a = acts[sig];
    u64 *me = mine();
    c->uc_sigmask = me[MASK];
    me[MASK] |= (a.sa_mask | (a.sa_flags & SA_NODEFER ? 0 : 1ul << sig)) & ~NEVER;
    if ((u32)a.sa_flags & SA_RESETHAND) acts[sig].sa_handler = SIG_DFL;
    if (a.sa_flags & SA_SIGINFO) a.sa_sigaction(sig, i, c); else a.sa_handler(sig);
    me[MASK] = c->uc_sigmask;
}
static void waiting(void) { for (u64 w; (w = mine()[WAITING] & ~mine()[MASK]);) { int sig = __builtin_ctzl(w); mine()[WAITING] &= ~(1ul << sig); raise(sig); } }

#ifndef XEV_MODEL
#define EACH_REGISTER(X) X(R8, r8) X(R9, r9) X(R10, r10) X(R11, r11) X(R12, r12) X(R13, r13) X(R14, r14) X(R15, r15) X(RDI, rdi) X(RSI, rsi) X(RBP, rbp) X(RBX, rbx) X(RDX, rdx) X(RAX, rax) X(RCX, rcx) X(RSP, rsp) X(RIP, rip) X(EFL, rflags)
__attribute__((used)) static void fault_main(struct faultframe *f, struct _libc_fpstate *fp) {
    int sig = f->vec == 6 ? SIGILL : f->vec == 0 || f->vec == 16 || f->vec == 19 ? SIGFPE : f->vec == 1 || f->vec == 3 ? SIGTRAP : f->vec == 17 ? SIGBUS : SIGSEGV;
    u64 *me = mine();
    if (!handled(sig) || me[MASK] >> sig & 1) { /* it happens once more without a handler, and the kernel writes down where */
        SC(fault, FAULT_HANDLER, 0);
        if (sig == SIGTRAP) _exit(128 + SIGTRAP);
        return;
    }
    siginfo_t i = {.si_signo = sig, .si_addr = (void *)(f->vec == 14 ? f->addr : f->vec == 13 ? 0 : f->r.rip)};
    i.si_code = sig == SIGILL ? ILL_ILLOPN : sig == SIGFPE ? f->vec ? FPE_FLTINV : FPE_INTDIV : sig == SIGTRAP ? TRAP_BRKPT : sig == SIGBUS ? BUS_ADRALN : f->there ? SEGV_ACCERR : SEGV_MAPERR;
    ucontext_t c = {.uc_stack = {(void *)me[ALT], me[ALT_SIZE] ? 0 : SS_DISABLE, me[ALT_SIZE]}};
#define X(there, here) c.uc_mcontext.gregs[REG_##there] = (greg_t)f->r.here;
    EACH_REGISTER(X)
#undef X
    c.uc_mcontext.gregs[REG_ERR] = (greg_t)f->err;
    c.uc_mcontext.gregs[REG_TRAPNO] = (greg_t)f->vec;
    c.uc_mcontext.gregs[REG_CR2] = (greg_t)f->addr;
    c.uc_mcontext.fpregs = fp;
    call(sig, &i, &c);
#define X(there, here) f->r.here = (u64)c.uc_mcontext.gregs[REG_##there];
    EACH_REGISTER(X)
#undef X
    waiting();
}
/* The kernel begins here, with the stack at the frame. What it does not keep are the registers for numbers. */
__attribute__((naked)) static void fault_entry(void) {
    __asm__("movq %%rdi, %%rbx\n xorl %%ebp, %%ebp\n subq $512, %%rsp\n fxsave (%%rsp)\n movq %%rsp, %%rsi\n call fault_main\n fxrstor (%%rsp)\n movl %0, %%eax\n movl %1, %%edi\n movq %%rbx, %%rsi\n syscall\n ud2" :: "i"(SYS_fault), "i"(FAULT_RETURN));
}
static void listen(void) { bool any = false; for (int i = 1; i < NSIG; i++) any |= FAULTS >> i & 1 && handled(i); SC(fault, FAULT_HANDLER, any ? (u64)fault_entry : 0); }
#else
static void listen(void) {}
#endif

int sigaction(int sig, const struct sigaction *now, struct sigaction *before) {
    if (sig < 1 || sig >= NSIG || (now && NEVER >> sig & 1)) { errno = EINVAL; return -1; }
    struct sigaction old = acts[sig];
    if (now) acts[sig] = *now;
    if (before) *before = old;
    if (now && FAULTS >> sig & 1) listen();
    return 0;
}
sighandler_t signal(int sig, sighandler_t f) { struct sigaction a = {.sa_handler = f, .sa_flags = SA_RESTART}, old; return sigaction(sig, &a, &old) ? SIG_ERR : old.sa_handler; }
int raise(int sig) {
    if (sig < 1 || sig >= NSIG) { errno = EINVAL; return -1; }
    sighandler_t f = acts[sig].sa_handler;
    if (f == SIG_IGN || (f == SIG_DFL && (sig == SIGCHLD || sig == SIGCONT || sig == SIGWINCH))) return 0;
    if (mine()[MASK] >> sig & 1) { mine()[WAITING] |= 1ul << sig; return 0; }
    if (f == SIG_DFL) { flush(); _exit(128 + sig); }
    siginfo_t i = {.si_signo = sig, .si_code = SI_USER, .si_pid = (int)SC(getpid)};
    ucontext_t c = {0};
    call(sig, &i, &c);
    waiting();
    return 0;
}
int pthread_sigmask(int how, const sigset_t *now, sigset_t *before) {
    u64 *me = mine(), old = me[MASK];
    if (now) {
        if (how != SIG_BLOCK && how != SIG_UNBLOCK && how != SIG_SETMASK) return EINVAL;
        me[MASK] = (how == SIG_BLOCK ? old | *now : how == SIG_UNBLOCK ? old & ~*now : *now) & ~NEVER;
    }
    if (before) *before = old;
    waiting();
    return 0;
}
int sigprocmask(int how, const sigset_t *now, sigset_t *before) { int e = pthread_sigmask(how, now, before); if (e) errno = e; return e ? -1 : 0; }
int sigaltstack(const stack_t *now, stack_t *before) {
    u64 *me = mine(), here = (u64)&me, was = me[ALT], size = me[ALT_SIZE];
    bool on = here > was && here <= was + size;
    if (now) {
        if (on) { errno = EPERM; return -1; }
        bool off = now->ss_flags & SS_DISABLE;
        if (!off && now->ss_size < MINSIGSTKSZ) { errno = ENOMEM; return -1; }
        i64 e = SC(fault, FAULT_STACK, off ? NULL : now->ss_sp, off ? 0 : now->ss_size);
        if (e < 0) { errno = (int)-e; return -1; }
        me[ALT] = off ? 0 : (u64)now->ss_sp;
        me[ALT_SIZE] = off ? 0 : now->ss_size;
    }
    if (before) *before = (stack_t){(void *)was, !size ? SS_DISABLE : on ? SS_ONSTACK : 0, size};
    return 0;
}
