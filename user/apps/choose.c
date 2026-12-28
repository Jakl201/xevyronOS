/* Asks the user for files or for a colour, on behalf of programs without the dialogs of gui.h, such as Firefox, and of scripts.
 *   choose [open|many|save|folder] [PATH] [TITLE] [KINDS] [FIRST]
 *   choose color [#RRGGBB] [TITLE] [COLORS]
 * PATH is the folder to begin with (it ends with a slash), for save also a name that is suggested. KINDS has one kind of file per line,
 * such as "Pictures|*.png;*.jpg"; a script, which has no arguments of several lines, writes \n between them. FIRST is the number of the one to begin with, from 0. COLORS are the ones to offer, with spaces between them.
 * The answer goes to the standard output: a path, for many one per line, or a colour. With KINDS the number of the kind that was
 * shown at the end comes first, in a line of its own. The result is 0, or 1 if nothing was chosen. */
#include <gui.h>

enum { COLOR = FILE_MANY + 1 };
static char path[1 << 20], title[80];
static int kind = FILE_OPEN, status = 1, parent, which, noffer;
static u32 color = 0xFF000000, offer[20];
static const char *kinds;

static void frame(struct ui *u) {
    ui_glass(u, R(0, 0, u->w, u->h), WIN_RADIUS, GLASS_WINDOW);
    int r = kind == COLOR ? ui_colordialog(u, title, &color, offer, noffer) : ui_filedialog(u, title, path, sizeof path, kind);
    if (r < 0) return;
    if (r) {
        if (kind == COLOR) printf("#%06x\n", color & 0xFFFFFF);
        else { if (kinds) printf("%d\n", which); printf("%s\n", path); }
        status = 0;
    }
    app_quit();
}
static int who_waits(void) {
    static struct procinfo p[256];
    int n = (int)SC(proclist, p, ARRAY_LEN(p)), me = getpid();
    for (int i = 0; i < n; i++) if (p[i].pid == me) return p[i].ppid;
    return parent;
}
static void tick(void) { if (who_waits() != parent) app_quit(); } /* nobody is waiting any more */
static const char *read_color(const char *s, u32 *c) { /* the next #rrggbb; what comes after it, or NULL */
    u32 v = 0;
    while (*s == ' ') s++;
    if (*s++ != '#') return NULL;
    for (int i = 0; i < 6; i++, s++) {
        int d = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : -1;
        if (d < 0) return NULL;
        v = v << 4 | (u32)d;
    }
    *c = 0xFF000000 | v;
    return *s && *s != ' ' ? NULL : s;
}

int main(int argc, char **argv) {
    static const char *const names[] = {"open", "many", "save", "folder", "color"}, *const titles[] = {"Open", "Open", "Save As", "Choose a Folder", "Choose a Colour"};
    static struct app a = {.icon = "files", .w = 652, .h = 484, .flags = WIN_FIXED, .frame = frame, .tick = tick, .tick_ms = 500};
    int k = 0;
    if (argc > 1) while (k < 5 && strcmp(argv[1], names[k])) k++;
    kind = k == 5 ? FILE_OPEN : (int[]){FILE_OPEN, FILE_MANY, FILE_SAVE_NEW, FILE_FOLDER, COLOR}[k];
    bool good = k < 5 && argc <= (k == 4 ? 5 : k == 3 ? 4 : 6);
    if (good && kind == COLOR) {
        if (argc > 2 && *argv[2]) good = read_color(argv[2], &color) != NULL;
        for (const char *s = argc > 4 ? argv[4] : ""; good && *s && noffer < (int)ARRAY_LEN(offer); noffer++) if (!(s = read_color(s, &offer[noffer]))) good = false;
        a.icon = "paint"; a.w = 352; a.h = 374 + (noffer ? (noffer + 9) / 10 : 2) * 28;
    }
    if (!good) die("usage: choose [open|many|save|folder] [PATH] [TITLE] [KINDS] [FIRST], or choose color [#RRGGBB] [TITLE] [COLORS]");
    if (kind != COLOR) {
        if (argc > 2) strlcpy(path, argv[2], sizeof path);
        if (argc > 4 && *argv[4]) {
            char *to = argv[4];
            for (const char *s = to; *s; s++) if (*s == '\\' && s[1] == 'n') { *to++ = '\n'; s++; } else *to++ = *s;
            *to = 0;
            kinds = argv[4];
        }
        if (argc > 5) which = MAX(0, atoi(argv[5]));
        ui_file_kinds(kinds, &which);
    }
    strlcpy(title, argc > 3 && *argv[3] ? argv[3] : titles[k], sizeof title);
    a.title = title;
    parent = who_waits();
    ui_sheet_plain(true);
    app_run(&a);
    return status;
}
