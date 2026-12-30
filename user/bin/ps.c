/* ps: List processes. ps -d also says what each of them is denied. */
#include <xev.h>

int main(int argc, char **argv) {
    static struct procinfo p[128];
    static const char *const st[] = {"run", "ready", "sleep", "zombie"}, *const denied[] = {"network", "files", "sound", "programs", "system", "code", "outside", "microphone", "camera"};
    bool more = argc > 1 && !strcmp(argv[1], "-d");
    if (argc > 1 + more) die("usage: ps [-d]");
    int n = (int)SC(proclist, p, 128);
    struct account a;
    printf("  PID  PPID  USER        THR  STATE       CPU     MEM  NAME\n");
    for (int i = n - 1; i >= 0; i--) {
        char who[32];
        if (account_find(NULL, p[i].uid, &a)) strlcpy(who, a.name, sizeof who); else snprintf(who, sizeof who, "%u", p[i].uid);
        printf("%5d %5d  %-10s %4u  %-6s %5lu.%02lus %6luK  %s", p[i].pid, p[i].ppid, who, p[i].threads, p[i].stopped ? "stop" : st[p[i].state], p[i].cpu_ns / 1000000000, p[i].cpu_ns / 10000000 % 100, p[i].mem_bytes >> 10, p[i].name);
        for (int k = 0, first = 1; more && k < (int)ARRAY_LEN(denied); k++) if (p[i].deny >> k & 1) { printf("%s%s", first ? "  without " : ", ", denied[k]); first = 0; }
        printf("\n");
    }
    return 0;
}
