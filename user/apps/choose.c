/* Asks the user for a file: choose [open|save|folder] [PATH] [TITLE]
 * PATH is the folder to begin with (it ends with a slash), for save also a name that is suggested.
 * The answer goes to the standard output. The result is 0, or 1 if nothing was chosen.
 * Programs without the dialogs of gui.h use this one, among them Firefox and scripts. */
#include <gui.h>

static char path[PATH_MAX], title[80];
static int kind = FILE_OPEN, status = 1, parent;

static void frame(struct ui *u) {
    ui_glass(u, R(0, 0, u->w, u->h), WIN_RADIUS, GLASS_WINDOW);
    int r = ui_filedialog(u, title, path, sizeof path, kind);
    if (r < 0) return;
    if (r) { printf("%s\n", path); status = 0; }
    app_quit();
}
static int who_waits(void) {
    static struct procinfo p[256];
    int n = (int)SC(proclist, p, ARRAY_LEN(p)), me = getpid();
    for (int i = 0; i < n; i++) if (p[i].pid == me) return p[i].ppid;
    return parent;
}
static void tick(void) { if (who_waits() != parent) app_quit(); } /* nobody is waiting any more */

int main(int argc, char **argv) {
    static const char *const kinds[] = {"open", "save", "folder"}, *const titles[] = {"Open", "Save As", "Choose a Folder"};
    static struct app a = {.icon = "files", .w = 652, .h = 484, .flags = WIN_FIXED, .frame = frame, .tick = tick, .tick_ms = 500};
    int k = 0;
    if (argc > 1) while (k < 3 && strcmp(argv[1], kinds[k])) k++;
    if (k == 3 || argc > 4) die("usage: choose [open|save|folder] [PATH] [TITLE]");
    kind = (int[]){FILE_OPEN, FILE_SAVE_NEW, FILE_FOLDER}[k];
    if (argc > 2) strlcpy(path, argv[2], sizeof path);
    strlcpy(title, argc > 3 && *argv[3] ? argv[3] : titles[k], sizeof title);
    a.title = title;
    parent = who_waits();
    ui_sheet_plain(true);
    app_run(&a);
    return status;
}
