/* A program that is so large that the kernel shows it from its file, page by page, instead of reading it as a whole (from 4 MB). Prints one line for each thing that is wrong.
 *   large             checks itself
 *   large wait FILE   waits until there is such a file, and then uses what it has never touched before */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define N (1u << 20)
static const uint32_t fixed[N] = {[0] = 7, [N / 2] = 9, [N - 1] = 11}; /* 4 MB that nobody writes */
static uint32_t table[65536] = {[0] = 1, [40000] = 40001, [65535] = 65536};
static char odd[] = "the end of what lies in the file";
static char zero[300000];
static int failed;
static void check(bool ok, const char *what) { if (!ok) { failed++; printf("large: %s (errno %d)\n", what, errno); } }
#ifdef __clang__
__attribute__((noinline, section(".text.far"), aligned(65536)))
#endif
static int far_away(int n) { return n * 3 + 1; }
static void look(void) {
    uint64_t s = 0;
    bool same = true;
    for (uint32_t i = 0; i < N; i++) s += fixed[i];
    check(s == 27 && fixed[0] == 7 && fixed[N - 1] == 11, "what is only read");
    for (uint32_t i = 0; i < 65536; i++) same &= table[i] == (i == 0 || i == 40000 || i == 65535 ? i + 1 : 0);
    check(same, "what can be written");
    same = true;
    for (size_t i = 0; i < sizeof zero; i++) same &= !zero[i];
    check(same, "what begins as zero");
    check(!strcmp(odd, "the end of what lies in the file") && far_away(4) == 13, "text and code");
}
int main(int argc, char **argv) {
    if (argc > 2) { for (int i = 0; i < 1000 && access(argv[2], F_OK); i++) usleep(10000); look(); puts(failed ? "wrong" : "large: still right"); return failed; }
    look();
    for (uint32_t i = 0; i < 65536; i++) table[i] = ~i; /* the next one that runs must not see it */
    memset(zero, 1, sizeof zero); odd[0] = 'T';
    check(open(argv[0], O_WRONLY) < 0 && errno == ETXTBSY, "it cannot be written while it runs");
    check(open(argv[0], O_RDWR | O_TRUNC) < 0 && errno == ETXTBSY, "nor emptied");
    check(truncate(argv[0], 0) < 0 && errno == ETXTBSY, "nor made shorter");
    void *page = (void *)((uintptr_t)&fixed[N / 2] & ~4095ul);
    check(!mprotect(page, 4096, PROT_READ | PROT_WRITE), "a page of it can be opened");
    volatile uint32_t *volatile nine = (volatile uint32_t *)((uintptr_t)page + ((uintptr_t)&fixed[N / 2] & 4095)); /* the compiler must not know that it is a constant */
    *nine = 5;
    check(!mprotect(page, 4096, PROT_READ) && *nine == 5, "and has a copy then");
    int fd = open(argv[0], O_RDONLY);
    struct stat st;
    uint32_t *f;
    check(fd >= 0 && !fstat(fd, &st) && (f = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0)) != MAP_FAILED, "it can read itself");
    size_t nines = 0, fives = 0;
    if (!failed) for (size_t i = 0; i < (size_t)st.st_size / 4096; i++) { size_t at = i * 1024 + ((uintptr_t)&fixed[N / 2] & 4095) / 4; nines += f[at] == 9 && !f[at ^ 1]; fives += f[at] == 5 && !f[at ^ 1]; }
    check(nines >= 1 && !fives, "and is unchanged there");
    if (!failed) puts("large: right");
    return failed;
}
