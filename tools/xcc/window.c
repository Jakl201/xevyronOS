/* <xevyron/window.h> together with POSIX: a window and a popup that tell what happens to them, one line for each event. Test program of tools/test_desktop.py.
 * Commands come from the file /tmp/window.do, one letter and up to four numbers in a line; it is removed when they are done. */
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xevyron/window.h>

static struct xw_surface area[2];
static int win, pop, size[2];
static char title[64] = "Drawn by hand";
static bool active, bar = true;
static char offer[200];             /* what the next presses drag to other programs: files, one path in a line, or text */
static int offers, later;           /* XW_FILES or XW_TEXTS; milliseconds until it is ready after the button was let go */

static void draw(int w, int h) {
    if (!xw_surface(&area[0], win, w, h)) { printf("no memory for %dx%d\n", w, h); return; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) area[0].px[y * w + x] = 0xFF000000 | (uint32_t)(x * 255 / w) << 16 | (uint32_t)(y * 255 / h) << 8 | 0x40;
    if (bar) xw_titlebar(area[0].px, w, w, title, active);
    xw_present(win, 0, 0, w, h);
    size[0] = w; size[1] = h;
}
static void draw_popup(int w, int h, uint32_t colour) {     /* a clear edge of 20 pixels, then a colour */
    if (!xw_surface(&area[1], pop, w, h)) return;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) area[1].px[y * w + x] = x < 20 || y < 20 || x >= w - 20 || y >= h - 20 ? 0 : colour;
    xw_present(pop, 0, 0, w, h);
}
static void *busy(void *arg) {                              /* other threads may draw */
    for (int i = 0; i < 200; i++) { for (int x = 0; x < 50; x++) area[0].px[(size[1] - 1 - (long)arg) * size[0] + x] = 0xFFFFFFFF; xw_present(win, 0, size[1] - 1 - (int)(long)arg, 50, 1); usleep(500); }
    return NULL;
}
static bool command(char *line) {
    int a = 0, b = 0, c = 0, d = 0;
    char *text = line + 2;
    sscanf(line + 1, "%d %d %d %d", &a, &b, &c, &d);
    line[strcspn(line, "\n")] = 0;
    switch (line[0]) {
    case 'p': pop = xw_popup(win, a, b, c, d); if (pop) draw_popup(c, d, 0xFFFF0000); printf("popup %s\n", pop ? "there" : "refused"); break;
    case 'P': printf("popup of a stranger %s\n", (b = xw_popup(a, 0, 0, 50, 50)) ? "there" : "refused"); break;
    case 'm': xw_place(pop, a, b); break;
    case 'g': draw_popup(a, b, 0xFF00FF00); break;
    case 'x': xw_destroy(pop); xw_surface_free(&area[1]); pop = 0; break;
    case 's': xw_size(win, a, b); break;
    case 'z': xw_state(win, a); break;
    case 'c': xw_cursor(win, a); break;
    case 'b': bar = false; xw_buttons(win, a, b); draw(size[0], size[1]); break;
    case 't': snprintf(title, sizeof title, "%s", text); xw_title(win, title); draw(size[0], size[1]); break;
    case 'w': xw_clip_set(text, strlen(text)); break;
    case 'r': { uint32_t n = xw_clip_number(); char *s = xw_clip_get(); printf("clipboard %u: %s\n", n, s ? s : "empty"); free(s); break; }
    case 'i': { struct xw_screen s = {0}; bool ok = xw_screen(&s); printf("screen %d %d,%d work %d,%d %dx%d\n", ok, s.w, s.h, s.work_x, s.work_y, s.work_w, s.work_h); break; }
    case 'j': { pthread_t t[4]; for (long i = 0; i < 4; i++) pthread_create(&t[i], NULL, busy, (void *)i); for (int i = 0; i < 4; i++) pthread_join(t[i], NULL); printf("four threads have drawn\n"); break; }
    case 'D': snprintf(offer, sizeof offer, "%s", text); for (char *c = offer; *c; c++) if (*c == '|') *c = '\n'; break;
    case 'd': offers = a; later = b; break;
    case 'n': xw_carry(win, 0); break;
    case 'h': printf("hanging\n"); fflush(stdout); sleep((unsigned)a); break;
    case 'q': return false;
    }
    return true;
}
static void brought(const struct xw_event *e, const char *how) {
    for (char *c = e->data; c && *c; c++) if (*c == '\n') *c = '|';
    printf("%s %s at %d,%d: %s\n", how, e->state == XW_TEXTS ? "text" : "files", e->x, e->y, e->data ? e->data : "unknown");
    free(e->data);
}
extern char **environ;
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1) {                                         /* once more, without the files of the user */
        posix_spawnattr_t a;
        pid_t p;
        posix_spawnattr_init(&a);
        posix_spawnattr_setdeny_np(&a, XEV_DENY_FILES);
        return posix_spawn(&p, argv[0], NULL, &a, (char *[]){argv[0], NULL}, environ) != 0;
    }
    int fd = xw_connect(), w = 500, h = 300;
    if (fd < 0) { printf("no desktop\n"); return 1; }
    if (xw_connect() != fd) return 2;
    win = xw_create(title, "paint", &w, &h, 200, 120, 0);
    if (!win) { printf("no window\n"); return 1; }
    printf("created %dx%d\n", w, h);
    draw(w, h);
    for (;;) {
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 50) < 0 && errno != EINTR) return 3;
        struct xw_event e;
        while (xw_next(&e)) {
            const char *who = e.win == win ? "window" : e.win && e.win == pop ? "popup" : "nobody";
            switch (e.type) {
            case XW_KEY: printf("key %d %s letter %d mods %d\n", e.code, e.down ? "down" : "up", e.ch, e.mods); break;
            case XW_MOUSE:
                if (e.kind == XW_MOVE) printf("%s moved %d,%d held %d%s\n", who, e.x, e.y, e.buttons, e.state ? " beside" : "");
                else if (e.kind == XW_ENTER) brought(&e, "entered by");
                else if (e.kind == XW_CARRY) printf("carried %d,%d\n", e.x, e.y);
                else if (e.kind == XW_DROP) brought(&e, "got");
                else if (e.kind == XW_WHEEL) printf("%s wheel %d\n", who, e.wheel);
                else if (e.kind == XW_LEAVE) printf("%s left\n", who);
                else printf("%s %s %d at %d,%d clicks %d mods %d%s\n", who, e.kind == XW_DOWN ? "press" : "release", e.buttons, e.x, e.y, e.clicks, e.mods, e.state ? " beside" : "");
                if (e.kind == XW_DOWN && e.win == win && bar && e.y < XW_TITLE_H) xw_drag(win);
                else if (e.kind == XW_DOWN && offers) xw_carry(win, offers);
                if (e.kind == XW_UP && e.state) { usleep((unsigned)later * 1000); xw_give(win, offers, offer, strlen(offer)); printf("given\n"); }
                break;
            case XW_SIZE: printf("size %dx%d state %d\n", e.w, e.h, e.state); if (e.w != size[0] || e.h != size[1]) draw(e.w, e.h); break;
            case XW_PLACE: printf("place %d,%d state %d\n", e.x, e.y, e.state); break;
            case XW_FOCUS: active = e.down; printf("focus %d\n", e.down); draw(size[0], size[1]); break;
            case XW_THEME: printf("theme\n"); draw(size[0], size[1]); break;
            case XW_SCREEN: printf("screen\n"); break;
            case XW_CLOSE: printf("close\n"); if (!strcmp(title, "Stays")) break; xw_destroy(win); return 0;
            case XW_LOST: printf("lost\n"); return 0;
            }
        }
        FILE *f = fopen("/tmp/window.do", "r");
        if (!f) continue;
        char line[200];
        bool on = true;
        while (on && fgets(line, sizeof line, f)) on = command(line);
        fclose(f);
        unlink("/tmp/window.do");
        printf("done\n");
        if (!on) return 0;
    }
}
