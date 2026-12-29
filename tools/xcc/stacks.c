/* What do the threads of a program wait for? Used by tools/webgl_conformance.py when a browser hangs.
 *   stacks PID              every thread: its registers, and the words on its stack that can be addresses in the program, the newest first
 *   stacks run PROGRAM ...  runs a program as its parent, because only a program with a parent can be looked at
 * tools/symbolize.py is for the kernel; the names of these addresses are in the symbols of the program (llvm-symbolizer -e firefox.elf). */
#include <xev.h>

int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "run")) {
        int pid = spawn(argv[2], argv + 2, NULL, 0), code = 0;
        if (pid < 0) die("stacks: %s: %s", argv[2], strerror(-pid));
        while (SC(waitpid, pid, &code, 0) == -EINTR) { }
        return code;
    }
    if (argc != 2) die("usage: stacks PID, or stacks run PROGRAM [WORD]...");
    int pid = atoi(argv[1]);
    i64 e = SC(debug, DBG_ATTACH, pid, 0, 0, 0);
    if (e < 0) die("stacks: %s", strerror((int)-e));
    struct dbgevent ev;
    SC(debug, DBG_WAIT, pid, 3000, &ev, 0);
    static u64 w[1024];
    for (int tid = 1; tid < 60000; tid++) {
        struct dbgregs r;
        if (SC(debug, DBG_GETREGS, pid, 0, &r, tid) < 0) continue;
        printf("THREAD %d rdi %lx rsi %lx rdx %lx at %lx:", tid, r.rdi, r.rsi, r.rdx, r.rip);
        for (int part = 0, shown = 0; part < 4 && shown < 80; part++) {
            i64 n = SC(debug, DBG_READ, pid, r.rsp + (u64)part * sizeof w, w, sizeof w);
            for (int i = 0; i < n / 8 && shown < 80; i++) if (w[i] > 0x400000 && w[i] < 0x20000000) { printf(" %lx", w[i]); shown++; }
            if (n < (i64)sizeof w) break;
        }
        printf("\n");
    }
    SC(debug, DBG_DETACH, pid, 0, 0, 0);
    return 0;
}
