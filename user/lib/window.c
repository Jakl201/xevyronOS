/* <xevyron/window.h>: windows for programs that draw every pixel themselves. A thread of its own takes the messages of the desktop, so that
 * none is lost and the desktop gets its sign of life while the program is busy; what it takes waits in a list. */
#include <gui.h>
#include <xevyron/window.h>

static struct port P;
static int server, server_pid, wake[2] = {-1, -1};
static struct mutex lock, one_at_a_time;
static struct node { struct xw_event e; struct node *next; } *first, *last;
static struct { int id, w, h; } made;
static u64 asked;               /* since when the program has not looked at the last wish to close */
static struct thread reader;
static struct { char s[DRAG_MAX]; size_t n; int part; bool lost; } brought; /* the paths that the desktop is telling, piece by piece */
static int over, at_x, at_y;    /* the window that something is dragged over, and where */
static volatile int out;        /* the window that drags something itself, until the button is let go */

/* ---- to the desktop ---- */
static void post(struct msg *m) { for (int i = 0; i < 1000 && port_send(server, m) == -EAGAIN; i++) sleep_ms(2); }
static void tell(int type, int win, int a, int b, int c, int d) {
    struct msg m = {.type = (u32)type};
    m.d[0] = win; m.d[1] = a; m.d[2] = b; m.d[3] = c; m.d[4] = d;
    post(&m);
}
static void tell_text(int type, int win, const char *s) {
    struct msg m = {.type = (u32)type};
    size_t n = strnlen(s, 51);
    while (n && ((u8)s[n] & 0xC0) == 0x80) n--; /* do not cut a character in half */
    m.d[0] = win;
    memcpy(m.s + 4, s, n);
    post(&m);
}

/* ---- from the desktop ---- */
static void add(const struct xw_event *e) {
    mutex_lock(&lock);
    struct node *same = NULL; /* of sizes, places and movements only the latest counts, as long as nothing else happened since */
    bool shape = e->type == XW_SIZE || e->type == XW_PLACE;
    if (shape) for (struct node *n = first; n; n = n->next) {
        if (n->e.win != e->win || (n->e.type != XW_SIZE && n->e.type != XW_PLACE)) same = NULL;
        else if (n->e.type == e->type && n->e.state == e->state) same = n;
    }
    else if (e->type == XW_MOUSE && (e->kind == XW_MOVE || e->kind == XW_CARRY) && last && last->e.type == XW_MOUSE && last->e.win == e->win && last->e.kind == e->kind && last->e.buttons == e->buttons && last->e.state == e->state) same = last;
    if (same) same->e = *e;
    else {
        struct node *n = malloc(sizeof *n);
        if (n) {
            n->e = *e; n->next = NULL;
            if (last) last->next = n; else { first = n; write(wake[1], "", 1); }
            last = n;
        }
    }
    mutex_unlock(&lock);
}
bool xw_next(struct xw_event *e) {
    mutex_lock(&lock);
    struct node *n = first;
    if (n) {
        *e = n->e;
        first = n->next;
        if (e->type == XW_CLOSE) asked = 0;
        if (!first) { char c; last = NULL; read(wake[0], &c, 1); } /* the pipe holds one byte as long as the list is not empty */
    }
    mutex_unlock(&lock);
    free(n);
    return n;
}
static bool piece(const struct msg *m) { /* -> it was the last one, and none is missing */
    size_t k = strnlen(m->s + 8, 48);
    int part = m->d[1] >> 16;
    if (!part) { brought.n = 0; brought.part = 0; brought.lost = false; }
    if (part != brought.part++ || brought.n + k >= sizeof brought.s) brought.lost = true;
    else { memcpy(brought.s + brought.n, m->s + 8, k); brought.n += k; }
    brought.s[brought.n] = 0;
    if (m->d[1] >> 8 & 1 && brought.lost) brought.s[0] = 0;
    return m->d[1] >> 8 & 1;
}
static char *data_of(bool text) { return text ? (char *)read_file(DRAG_TEXT, NULL) : *brought.s ? strdup(brought.s) : NULL; }
static void mouse(struct xw_event *e, int bits) { /* what lies on the pointer */
    if (e->win == out) {
        if (e->kind == XW_MOVE || e->kind == XW_UP) e->state = bits != 0;
        if (e->kind == XW_DOWN || (e->kind == XW_UP && e->buttons & 1)) out = 0;
        return;
    }
    bool on = bits && e->kind == XW_MOVE;
    if (over && (over != e->win || !on)) {
        if (e->kind != XW_LEAVE || over != e->win) add(&(struct xw_event){.type = XW_MOUSE, .win = over, .kind = XW_LEAVE, .x = -1, .y = -1});
        over = 0;
    }
    if (!on) return;
    e->state = bits & 128 ? XW_TEXTS : XW_FILES;
    e->kind = over ? XW_CARRY : XW_ENTER;
    if (!over) e->data = data_of(bits & 128);
    over = e->win; at_x = e->x; at_y = e->y;
}
static void take(const struct msg *m) {
    struct xw_event e = {.win = m->d[0]};
    switch (m->type) {
    case GUI_CREATED: mutex_lock(&lock); made.w = m->d[1]; made.h = m->d[2]; made.id = m->d[0] ?: -1; mutex_unlock(&lock); return;
    case GUI_KEY: e.type = XW_KEY; e.code = m->d[1]; e.down = m->d[2]; e.mods = m->d[3]; e.ch = m->d[4]; break;
    case GUI_MOUSE: e.type = XW_MOUSE; e.kind = m->d[1]; e.x = m->d[2]; e.y = m->d[3]; e.buttons = m->d[4] & 63; e.mods = m->d[4] >> 8; e.wheel = m->d[5]; e.clicks = m->d[6]; mouse(&e, m->d[4] & 192); break;
    case GUI_DROP:
        if (!piece(m) || m->d[1] & DROP_SOON) return;
        e.type = XW_MOUSE; e.kind = XW_DROP; e.x = at_x; e.y = at_y;
        e.state = m->d[1] & DROP_TEXT ? XW_TEXTS : XW_FILES;
        e.data = data_of(m->d[1] & DROP_TEXT);
        over = 0;
        break;
    case GUI_RESIZE: e.type = XW_SIZE; e.w = m->d[1]; e.h = m->d[2]; e.state = m->d[3] ? XW_FULL : 0; break;
    case GUI_MOVED: e.type = XW_PLACE; e.x = m->d[1]; e.y = m->d[2]; e.state = m->d[3]; break;
    case GUI_FOCUS: e.type = XW_FOCUS; e.down = m->d[1]; break;
    case GUI_THEME: e.type = XW_THEME; break;
    case GUI_SCREEN: e.type = XW_SCREEN; e.win = 0; break;
    case GUI_READ: { /* nobody here knows what the pictures say */
        struct msg r = {.type = GUI_READ};
        read_answer("", 0);
        port_send(m->d[1], &r);
        return;
    }
    case GUI_CLOSE:
        if (asked && clock_ms() > asked + 10000) return; /* the program hangs: no sign of life, and the desktop ends it */
        tell(GUI_CLOSE, m->d[0], 0, 0, 0, 0);
        if (asked) return;
        asked = clock_ms();
        e.type = XW_CLOSE;
        break;
    default: return;
    }
    add(&e);
}
static void take_all(void *arg) {
    (void)arg;
    struct msg m;
    for (;;) {
        int r = port_recv(P.fd, &m, 1000);
        if (!r) { if (m.pid == server_pid) take(&m); continue; }
        if (port_find("desktop") == server) continue;
        add(&(struct xw_event){.type = XW_LOST});
        return;
    }
}
int xw_connect(void) {
    mutex_lock(&one_at_a_time);
    if (wake[0] < 0 && (server = port_find("desktop")) > 0 && !port_open(&P, NULL, 0)) {
        struct msg m = {.type = GUI_SCREEN};
        m.d[0] = P.id;
        post(&m);
        if (!port_recv(P.fd, &m, 5000) && m.type == GUI_SCREEN && !pipe(wake)) { server_pid = m.pid; theme_load(); thread_start(&reader, take_all, NULL); }
        else close(P.fd);
    }
    mutex_unlock(&one_at_a_time);
    return wake[0];
}
bool xw_screen(struct xw_screen *s) { /* over a port of its own: the answer must not wait behind events */
    struct port p;
    struct msg m = {.type = GUI_SCREEN};
    if (server <= 0 || port_open(&p, NULL, 0)) return false;
    m.d[0] = p.id;
    post(&m);
    bool ok = !port_recv(p.fd, &m, 3000) && m.pid == server_pid && m.type == GUI_SCREEN;
    if (ok) *s = (struct xw_screen){m.d[0], m.d[1], m.d[2], m.d[3], m.d[4], m.d[5]};
    close(p.fd);
    return ok;
}

/* ---- windows ---- */
static int create(struct msg *m, int *w, int *h) {
    int id = 0;
    mutex_lock(&one_at_a_time);
    made.id = 0;
    m->type = GUI_CREATE;
    m->d[0] = P.id;
    post(m);
    for (int i = 0; i < 5000 && !id; i++) {
        mutex_lock(&lock);
        id = made.id;
        if (id) { *w = made.w; *h = made.h; }
        mutex_unlock(&lock);
        if (!id) sleep_ms(1);
    }
    mutex_unlock(&one_at_a_time);
    return MAX(id, 0);
}
int xw_create(const char *title, const char *icon, int *w, int *h, int min_w, int min_h, int flags) {
    struct msg m = {0};
    m.d[1] = *w; m.d[2] = *h; m.d[3] = WIN_TOLD | (flags & XW_FIXED ? WIN_FIXED : 0); m.d[4] = min_w; m.d[5] = min_h;
    int id = wake[0] < 0 ? 0 : create(&m, w, h);
    if (!id) return 0;
    const char *app = getenv("APP_ID");
    char name[48];
    snprintf(name, sizeof name, "app:%s", app ? app : "");
    tell_text(GUI_ICON, id, app ? name : icon);
    tell_text(GUI_TITLE, id, title);
    return id;
}
int xw_popup(int parent, int x, int y, int w, int h) {
    struct msg m = {0};
    m.d[1] = w; m.d[2] = h; m.d[3] = WIN_POPUP; m.d[4] = x; m.d[5] = y; m.d[6] = parent;
    return wake[0] < 0 ? 0 : create(&m, &w, &h);
}
void xw_destroy(int win) { tell(GUI_DESTROY, win, 0, 0, 0, 0); }
void xw_place(int win, int x, int y) { tell(GUI_PLACE, win, x, y, 0, 0); }
void xw_title(int win, const char *title) { tell_text(GUI_TITLE, win, title); }
void xw_size(int win, int w, int h) { tell(GUI_SIZE, win, w, h, 0, 0); }
void xw_cursor(int win, int shape) { tell(GUI_CURSOR, win, shape, 0, 0, 0); }
void xw_buttons(int win, int x, int y) { tell(GUI_LIGHTS, win, x, y, 0, 0); }
void xw_drag(int win) { tell(GUI_DRAG, win, 0, 0, 0, 0); }
void xw_state(int win, int what) { tell(GUI_ZOOM, win, what, 0, 0, 0); }

/* ---- pictures ---- */
void xw_surface_free(struct xw_surface *s) {
    if (s->px) munmap(s->px, (size_t)s->w * (size_t)s->h * 4);
    if (s->id) SC(shm_close, s->id);
    *s = (struct xw_surface){0};
}
bool xw_surface(struct xw_surface *s, int win, int w, int h) {
    size_t bytes = (size_t)w * (size_t)h * 4;
    i64 id = SC(shm_create, bytes), p = -1;
    if (id >= 0) { SC(shm_grant, id, server_pid); p = SC(shm_map, id, bytes); if (p < 0) SC(shm_close, id); }
    if (p < 0) return false;
    xw_surface_free(s);
    *s = (struct xw_surface){(u32 *)p, w, h, (int)id};
    tell(GUI_BUFFER, win, (int)id, w, h, 0);
    return true;
}
void xw_present(int win, int x, int y, int w, int h) { tell(GUI_PRESENT, win, x, y, w, h); }
void xw_titlebar(u32 *px, int w, int stride, const char *title, bool focused) {
    struct canvas c = {px, w, TITLE_H, stride, {0, 0, w, TITLE_H}};
    theme_load();
    g_clear(&c, c.clip, premul(T.bg));
    g_text_fit(&c, F_BOLD, R(90, 0, w - 180, TITLE_H), title, focused ? T.text : T.faint, 0);
}

/* ---- dragging ---- */
void xw_carry(int win, int what) { if (what) out = win; tell(GUI_CARRY, win, what, 0, 0, 0); }
void xw_give(int win, int what, const char *data, size_t n) {
    size_t i = 0;
    if (what == XW_TEXTS) { if (write_file(DRAG_TEXT, data, n)) return; n = 0; }
    else if (n >= DRAG_MAX) for (n = DRAG_MAX - 1; n && data[n] != '\n';) n--; /* whole paths only */
    do {
        struct msg m = {.type = GUI_GIVE};
        size_t k = MIN(n - i, 48ul);
        memcpy(m.s + 8, data + i, k);
        i += k;
        m.d[0] = win; m.d[1] = (what == XW_TEXTS ? DROP_TEXT : 0) | (i >= n) << 8;
        post(&m);
    } while (i < n);
}

/* ---- clipboard ---- */
void xw_clip_set(const char *s, size_t n) { clip_set(s, n); }
char *xw_clip_get(void) { return clip_get(); }
u32 xw_clip_number(void) {
    struct stat st;
    return stat("/tmp/.clipboard", &st) ? 0 : (u32)(st.ino * 31 + (u64)st.mtime * 7 + st.size) | 1; /* each text is a file of its own */
}
