/* What came with the port of SpiderMonkey: a program handles its own faults, blocks signals, and knows where its stacks are.
 * Prints one line for each thing that is wrong. With an argument it does something that has to end it. */
#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#define PAGE 4096
static int checks, failed;
static void check(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; printf("faults.c:%d: %s (errno %d)\n", line, what, errno); } }
#define CHECK(x) check(x, #x, __LINE__)
static void catch(int sig, void (*f)(int, siginfo_t *, void *), int flags) { struct sigaction a; memset(&a, 0, sizeof a); a.sa_sigaction = f; a.sa_flags = SA_SIGINFO | flags; CHECK(!sigaction(sig, &a, NULL)); }

static char *area;
static volatile int count, code, where_ok;
static void open_page(int sig, siginfo_t *i, void *c) { (void)c; count++; code = i->si_code; where_ok = sig == SIGSEGV && (char *)i->si_addr >= area && (char *)i->si_addr < area + 64 * PAGE; mprotect((char *)((unsigned long)i->si_addr & ~(PAGE - 1ul)), PAGE, PROT_READ | PROT_WRITE); }
/* Every register, also those a system call destroys, and the numbers in xmm have to be the same afterwards. */
static double mix(volatile char *p, long a, long b, double x, double y) { long c = a * 3, d = b * 5, e = a ^ b, f = a + b, g = a - b, h = a | b; double z = x * y, w = x - y; *p = 7; return (double)(c + d + e + f + g + h + a + b) + z + w + x + y; }
static void t_memory(void) {
    static char other[PAGE]; double want = mix(other, 1234567, 7654321, 1.25, 3.5);
    area = mmap(NULL, 64 * PAGE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); CHECK(area != MAP_FAILED); catch(SIGSEGV, open_page, 0);
    for (int i = 0; i < 64; i++) { double got = mix(area + i * PAGE + i, 1234567, 7654321, 1.25, 3.5); if (got != want || area[i * PAGE + i] != 7) { CHECK(!"the registers survive"); break; } }
    CHECK(count == 64 && where_ok && code == SEGV_ACCERR);
}
static void *each(void *arg) { long n = (long)arg; for (int k = 0; k < 40; k++) { char *p = mmap(NULL, PAGE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (p == MAP_FAILED) return (void *)1; p[n] = (char)(n + k); if (p[n] != (char)(n + k)) return (void *)1; munmap(p, PAGE); } return NULL; }
static void open_any(int sig, siginfo_t *i, void *c) { (void)sig; (void)c; mprotect((char *)((unsigned long)i->si_addr & ~(PAGE - 1ul)), PAGE, PROT_READ | PROT_WRITE); }
static void t_threads(void) { pthread_t t[6]; void *r; catch(SIGSEGV, open_any, 0); for (long i = 0; i < 6; i++) CHECK(!pthread_create(&t[i], NULL, each, (void *)i)); for (int i = 0; i < 6; i++) CHECK(!pthread_join(t[i], &r) && !r); }

/* The handler goes on somewhere else, as the traps of WebAssembly do. */
#ifdef __clang__
static void skip(int sig, siginfo_t *i, void *c) { ucontext_t *u = c; greg_t *g = u->uc_mcontext.gregs; count = sig; where_ok = sig == SIGFPE || (greg_t)i->si_addr == g[REG_RIP]; g[REG_RAX] = 4711; g[REG_R11] = 11; g[REG_RCX] = 12; u->uc_mcontext.fpregs->_xmm[0] = 0; u->uc_mcontext.fpregs->_xmm[1] = 0x40080000; g[REG_RIP] = g[REG_R8]; }
static void t_context(void) {
    long a, r11, rcx; double x;
    catch(SIGILL, skip, 0); catch(SIGFPE, skip, 0); catch(SIGTRAP, skip, 0);
    __asm__ volatile("leaq 1f(%%rip), %%r8\n xorps %%xmm0, %%xmm0\n ud2\n1: movq %%r11, %1\n movsd %%xmm0, %3" : "=a"(a), "=r"(r11), "=c"(rcx), "=m"(x) :: "r8", "r11", "xmm0", "cc"); CHECK(a == 4711 && r11 == 11 && rcx == 12 && x == 3.0 && count == SIGILL && where_ok);
    __asm__ volatile("leaq 1f(%%rip), %%r8\n xorl %%ecx, %%ecx\n xorl %%edx, %%edx\n movl $1, %%eax\n divl %%ecx\n1:" : "=a"(a), "=c"(rcx) :: "rdx", "r8", "r11", "xmm0", "cc"); CHECK(a == 4711 && count == SIGFPE);
    __asm__ volatile("leaq 1f(%%rip), %%r8\n int3\n1:" : "=a"(a) :: "rcx", "r8", "r11", "xmm0", "cc"); CHECK(a == 4711 && count == SIGTRAP);
    signal(SIGILL, SIG_DFL); signal(SIGFPE, SIG_DFL); signal(SIGTRAP, SIG_DFL);
}
#else
static void t_context(void) {}
#endif

static char alt[32768];
static jmp_buf back;
static volatile int inside;
static void too_deep(int sig, siginfo_t *i, void *c) { char here; (void)sig; (void)i; (void)c; inside = &here > alt && &here < alt + sizeof alt; longjmp(back, 1); }
static int dig(volatile int n) { volatile char pad[512]; pad[0] = (char)n; return n < 0 ? 0 : dig(n + 1) + pad[0]; }
static void t_stack(void) { /* a stack that is full: the handler needs another one */
    stack_t s, old; memset(&s, 0, sizeof s); s.ss_sp = alt; s.ss_size = sizeof alt; CHECK(!sigaltstack(&s, &old) && old.ss_flags == SS_DISABLE && !sigaltstack(NULL, &old) && old.ss_sp == alt && !old.ss_flags); s.ss_size = 100; CHECK(sigaltstack(&s, NULL) == -1 && errno == ENOMEM);
    for (int i = 0; i < 3; i++) { catch(SIGSEGV, too_deep, SA_ONSTACK | SA_NODEFER); if (!setjmp(back)) { dig(1); CHECK(!"the end was reached"); } CHECK(inside); inside = 0; }
    s.ss_flags = SS_DISABLE; CHECK(!sigaltstack(&s, NULL)); signal(SIGSEGV, SIG_DFL);
}
static void counted(int sig) { count++; if (count == 1 && raise(sig)) count = 99; }
static void t_mask(void) {
    sigset_t s, old; sigemptyset(&s); sigaddset(&s, SIGUSR1); count = 0; signal(SIGUSR1, counted);
    CHECK(!raise(SIGUSR1) && count == 2); /* the second one waited for the end of the first */
    count = 5; CHECK(!sigprocmask(SIG_BLOCK, &s, &old) && !sigismember(&old, SIGUSR1) && !raise(SIGUSR1) && count == 5); CHECK(!sigprocmask(SIG_SETMASK, &old, &s) && count == 6 && sigismember(&s, SIGUSR1)); CHECK(sigprocmask(7, &s, NULL) == -1 && errno == EINVAL);
    CHECK(signal(SIGUSR1, SIG_DFL) == counted && signal(SIGKILL, counted) == SIG_ERR);
}
static bool mine(size_t least) { char here; void *lo; size_t n; pthread_attr_t a; return !pthread_getattr_np(pthread_self(), &a) && !pthread_attr_getstack(&a, &lo, &n) && &here > (char *)lo && &here < (char *)lo + n && n >= least; }
static void *big(void *arg) { char name[16]; (void)arg; return (void *)(long)(mine(3 << 20) && dig(-1) == 0 && !pthread_setname_np(pthread_self(), "digger") && !pthread_getname_np(pthread_self(), name, sizeof name) && !strcmp(name, "digger") && pthread_setname_np(pthread_self(), "much longer than that") == ERANGE); }
static int use(int n) { volatile char pad[1024]; pad[0] = 1; pad[1023] = 1; return n ? use(n - 1) + pad[0] : 0; }
static void t_places(void) { pthread_t t; pthread_attr_t a; void *r; CHECK(mine(7 << 20)); CHECK(use(6000) == 6000); pthread_attr_init(&a); pthread_attr_setstacksize(&a, 3 << 20); CHECK(!pthread_create(&t, &a, big, NULL) && !pthread_join(t, &r) && r); }

static void again(int sig, siginfo_t *i, void *c) { (void)sig; (void)i; (void)c; *(volatile int *)16 = 1; }
static void nothing(int sig) { (void)sig; }
int main(int argc, char **argv) {
    if (argc > 1) {
        sigset_t s; sigemptyset(&s); sigaddset(&s, SIGSEGV);
        if (!strcmp(argv[1], "again")) catch(SIGSEGV, again, 0);                                       /* a fault in the handler */
        if (!strcmp(argv[1], "blocked")) { signal(SIGSEGV, nothing); sigprocmask(SIG_BLOCK, &s, NULL); }
        if (!strcmp(argv[1], "ignored")) signal(SIGSEGV, SIG_IGN);
        if (!strcmp(argv[1], "deep")) { signal(SIGSEGV, nothing); return dig(1); }                     /* no room for the frame */
        *(volatile int *)8 = 1;
        return 0;
    }
    static const struct { const char *name; void (*f)(void); } t[] = {{"memory", t_memory}, {"threads", t_threads}, {"context", t_context}, {"stack", t_stack}, {"mask", t_mask}, {"places", t_places}};
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) { int before = failed; t[i].f(); if (failed != before) printf("faults: %s FAILED\n", t[i].name); fflush(stdout); }
    printf("faults: %d checks, %d failed\n", checks, failed); return failed != 0;
}
