/* Windows for programs that draw every pixel themselves and are written for POSIX or C++. <gui.h> has the toolkit of the system and
 * does not go together with <unistd.h>; this header goes together with everything. Every function may be called from every thread. */
#ifndef _XEVYRON_WINDOW_H
#define _XEVYRON_WINDOW_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

struct xw_screen { int w, h, work_x, work_y, work_w, work_h; };     /* work: what menu bar and Dock leave free */
int  xw_connect(void);                                              /* a descriptor that poll() finds readable when there are events; -1: there is no desktop */
bool xw_screen(struct xw_screen *s);

/* ---- events ---- */
enum {
    XW_KEY = 1,             /* code: as KEY_* in <xevyron/abi.h>, ch: the letter in the layout of the user or 0, down, mods */
    XW_MOUSE,               /* kind, x, y, buttons, mods; wheel: positive is away from the user; clicks: 2 for a double click */
    XW_SIZE,                /* w, h: draw a surface of this size and present it. state: XW_FULL or 0 */
    XW_PLACE,               /* x, y on the screen, state */
    XW_FOCUS,               /* down: has it now */
    XW_CLOSE,               /* the user wants to close the window */
    XW_THEME,               /* the settings for colours have changed */
    XW_SCREEN,              /* resolution or work area have changed */
    XW_LOST,                /* the desktop is gone, and with it all windows */
};
enum { XW_MOVE, XW_DOWN, XW_UP, XW_WHEEL, XW_LEAVE, XW_ENTER, XW_CARRY, XW_DROP };               /* kind; buttons: the ones that are held, for XW_DOWN and XW_UP the one it is about. 1 left, 2 right, 4 middle */
enum { XW_SHIFT = 1, XW_CTRL = 2, XW_ALT = 4, XW_ALTGR = 8, XW_SUPER = 16, XW_CAPS = 32 };
enum { XW_MINIMIZED = 2, XW_MAXIMIZED = 4, XW_TILED = 8, XW_FULL = 32 };   /* state */
struct xw_event { int type, win, kind, x, y, w, h, buttons, wheel, clicks, mods, code, ch, down, state; char *data; };    /* data: for free(), only with XW_ENTER and XW_DROP */
bool xw_next(struct xw_event *e);                                   /* false: there is none. It does not wait */

/* ---- windows: they appear with the first picture. The desktop rounds the corners and draws three buttons at the upper left ---- */
#define XW_FIXED 1                                                  /* not resizable */
#define XW_BUTTONS_W 76                                             /* so much of the upper left belongs to the buttons */
#define XW_TITLE_H 40                                               /* height of a usual title bar */
int  xw_create(const char *title, const char *icon, int *w, int *h, int min_w, int min_h, int flags);   /* w, h: the size it got. -> number of the window, 0 */
int  xw_popup(int parent, int x, int y, int w, int h);              /* a menu or a hint: without frame, shadow and focus, above its parent and moving with it. x, y inside the parent.
                                                                     * Its pixels may be translucent (premultiplied); presses go through where they are less than half opaque */
void xw_destroy(int win);                                           /* popups go with their parent */
void xw_place(int popup, int x, int y);
void xw_title(int win, const char *title);
void xw_size(int win, int w, int h);                                /* asks for another size; XW_SIZE follows */
void xw_cursor(int win, int shape);
enum { XW_ARROW, XW_TEXT, XW_HAND, XW_H, XW_V, XW_NWSE, XW_NESW, XW_ALL, XW_CROSS, XW_NONE };
void xw_buttons(int win, int x, int y);                             /* centre of the close button */
void xw_drag(int win);                                              /* the last press moves the window; no XW_UP follows it */
enum { XW_ZOOM, XW_FULLSCREEN, XW_BACK, XW_WATCHED, XW_MINIMIZE, XW_RAISE };
void xw_state(int win, int what);                                   /* XW_ZOOM: between the size of the user and the work area. XW_WATCHED: for films, once a minute, the screen stays on */

/* ---- pictures ---- */
struct xw_surface { uint32_t *px; int w, h, id; };                  /* 0xAARRGGBB, w pixels in a line, shared with the desktop */
bool xw_surface(struct xw_surface *s, int win, int w, int h);       /* new memory for this window, black; the old one is given back. It replaces what is on the screen with the next xw_present() */
void xw_surface_free(struct xw_surface *s);
void xw_present(int win, int x, int y, int w, int h);               /* this part has changed */
void xw_titlebar(uint32_t *px, int w, int stride, const char *title, bool focused);     /* draws the usual title bar into the first XW_TITLE_H lines */

/* ---- dragging between programs ----
 * Something comes: XW_MOUSE with the kinds XW_ENTER, XW_CARRY for each movement, and then XW_LEAVE or XW_DROP. state says what it is, data the paths of the files, one in a line,
 * or the text. With XW_ENTER data may be NULL: it is not known yet, or the program may not read the files of the user.
 * Something goes: after XW_DOWN the program calls xw_carry(). It keeps the pointer, and draws what it drags as a popup less than half opaque. With XW_MOVE and XW_UP state is 1
 * while somebody else is below the pointer. If it was 1 with XW_UP, xw_give() hands it over, at once or when it is ready. */
enum { XW_FILES = 1, XW_TEXTS };
void xw_carry(int win, int what);                                   /* 0: no longer, the user has thought better of it */
void xw_give(int win, int what, const char *data, size_t n);

/* ---- clipboard ---- */
void xw_clip_set(const char *utf8, size_t n);
char *xw_clip_get(void);                                            /* for free(); NULL: it is empty */
uint32_t xw_clip_number(void);                                      /* another one after each change */

#ifdef __cplusplus
}
#endif
#endif
