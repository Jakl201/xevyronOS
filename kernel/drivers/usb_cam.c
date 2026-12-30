/* Cameras at USB that follow the standard "USB Video Class" (UVC), as nearly all do, also those that are built into notebooks.
 *
 * A camera says which sizes, rates and formats it has. We take JPEG, YUY2 and NV12; programs convert them. To begin, both sides agree
 * on one of them, then the device gets its place in the time of the wires: one of its "alternate settings", which differ in how much
 * they may send in each interval. A picture arrives in many packets, each with a small header; one bit in it changes with every picture.
 *
 * Packets are put together by the interrupt handler, in one of a few buffers. Whoever wants a picture gets the newest one, so a slow
 * program misses some and never sees old ones. Several programs can look at the same time, if they want the same format. The camera
 * is only on while somebody has asked for it. A picture with a gap in it is thrown away. */
#include <usb.h>
#include <vfs.h>
#include <ipc.h>
#include <mm.h>
#include <klog.h>

#define MS 1000000ull
#define CAMERAS 4
#define MODES 128
#define SETTINGS 32
#define FRAMES 4
#define LARGEST (64u << 20)

enum { ASK_NOTHING, ASK_START, ASK_STOP };
enum { H_ID = 1, H_END = 2, H_ERROR = 0x40 };   /* bits in the header of a packet */
struct setting { u8 number, addr, burst, mult, interval; u16 mps; u32 load; }; /* load: bytes in one interval */
struct choice { struct cameramode m; u32 bytes; u8 format, frame; };           /* bytes: the largest picture, as the device says */
struct usb_cam {
    struct usb_dev *usb;                        /* only valid as long as `gone` is not set */
    struct usb_cam *next;
    struct usb_ep *ep;
    volatile bool gone;
    int refs, index;
    u8 iface;
    bool bulk;
    u16 version;
    struct mutex lock;                          /* beginning and end, one after the other */
    struct waitq q, news;
    volatile u8 ask;                            /* what the thread of the controller shall do */
    int answer;
    char name[64], id[32];
    struct choice choice[MODES];
    struct setting setting[SETTINGS];
    int choices, settings;
    /* while it is on */
    int users;
    const struct choice *now;
    u32 payload, room;                          /* what comes under one header at most; the size of a buffer */
    u8 *frame[FRAMES];
    u32 length[FRAMES], busy[FRAMES];           /* busy: how many are copying it */
    u64 when[FRAMES];
    int filling, newest;
    u32 got, inside, number, odd;               /* inside: bulk, how much of this payload is still to come */
    u8 id_bit;                                  /* 2: none has been seen yet */
    bool bad, over, no_id, ends;                /* something is missing; the picture is complete; the device does not turn the bit over; it says when a picture is complete */
};
struct view { struct usb_cam *cam; u32 seen; bool on; }; /* one open file */
static struct usb_cam *cams[CAMERAS];

static u16 le16(const u8 *b) { return (u16)(b[0] | b[1] << 8); }
static u32 le32(const u8 *b) { return le16(b) | (u32)le16(b + 2) << 16; }
static void put32(u8 *b, u32 v) { for (int i = 0; i < 4; i++) b[i] = (u8)(v >> 8 * i); }

static void buffers_free(struct usb_cam *c) { for (int i = 0; i < FRAMES; i++) { vfree(c->frame[i]); c->frame[i] = NULL; } }
static void put(struct usb_cam *c) {
    if (--c->refs) return;
    buffers_free(c);
    kfree(c);
}

/* ---- packets, in the interrupt handler ---- */
static void picture_end(struct usb_cam *c) {
    const struct cameramode *m = &c->now->m;
    const u8 *b = c->frame[c->filling];
    u32 n = c->got, whole = m->format == CAMERA_YUY2 ? m->width * m->height * 2u : m->width * m->height * 3u / 2;
    bool good = !c->bad && (m->format == CAMERA_JPEG ? n > 4 && b[0] == 0xFF && b[1] == 0xD8 : n >= whole);
    c->got = 0;
    c->bad = false;
    if (!good) return;
    int next = -1;
    for (int i = 0; i < FRAMES; i++) if (i != c->filling && !c->busy[i] && (next < 0 || i != c->newest)) next = i;
    if (next < 0) return;                       /* everybody is still copying: this one is written over */
    c->length[c->filling] = m->format == CAMERA_JPEG ? n : whole;
    c->when[c->filling] = now_ns();
    c->newest = c->filling;
    c->filling = next;
    if (!++c->number) c->number = 1;
    wq_wake_all(&c->news);
    poll_notify();
}
static void add(struct usb_cam *c, const u8 *b, u32 n) {
    if (c->over && !c->no_id) { c->odd += n != 0; return; } /* after the end of a picture, before the next one */
    c->over = false;
    if (c->got && c->now->m.format == CAMERA_JPEG && n > 2 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) c->got = 0; /* a new one: the rest of the last one never came */
    if (n > c->room - c->got) { c->bad = true; return; }
    memcpy(c->frame[c->filling] + c->got, b, n);
    c->got += n;
}
static void head(struct usb_cam *c, const u8 *b) {
    u8 bit = b[1] & H_ID;
    if (bit != c->id_bit) {
        if (c->got) {                           /* some never say that a picture is complete. If this one does, its end has been lost */
            c->bad |= c->ends;
            picture_end(c);
        }
        c->id_bit = bit;
        c->over = false;
        c->bad = false;
        c->odd = 0;
    }
    if (b[1] & H_ERROR) c->bad = true;
}
static void tail(struct usb_cam *c, u8 bits) {
    if (!(bits & H_END)) return;
    c->ends = true;
    if (c->over && c->odd) { if (c->odd > 2) c->no_id = true; c->got = 0; c->bad = false; return; }
    if (c->got || c->bad) picture_end(c);
    c->over = true;
}
static void packet(struct usb_ep *e, const u8 *b, u32 n) {
    struct usb_cam *c = e->arg;
    if (!b) { c->bad = true; c->inside = 0; return; }
    if (!c->bulk) {
        if (n < 2 || b[0] < 2 || b[0] > n) return; /* it had nothing to say */
        head(c, b);
        add(c, b + b[0], n - b[0]);
        tail(c, b[1]);
        return;
    }
    /* A payload ends with a transfer that is not full, or when it has the size that was agreed on. */
    static u8 bits[CAMERAS];
    bool last = n < e->len;
    while (n) {
        u32 k;
        if (c->inside) add(c, b, k = MIN(n, c->inside));
        else {
            if (n < 2 || b[0] < 2 || b[0] > n) return;
            head(c, b);
            bits[c->index] = b[1];
            c->inside = c->payload;
            add(c, b + b[0], (k = MIN(n, c->inside)) - b[0]);
        }
        c->inside -= k;
        b += k;
        n -= k;
        if (!c->inside) tail(c, bits[c->index]);
    }
    if (last && c->inside) { c->inside = 0; tail(c, bits[c->index]); }
}

/* ---- beginning and end, in the thread of the controller ---- */
/* Both sides say what they want until they agree. -> bytes that one payload can have, or an error */
static i64 negotiate(struct usb_cam *c, const struct choice *k) {
    struct usb_dev *d = c->usb;
    u8 p[48] = {0};
    int size = c->version >= 0x150 ? 48 : c->version >= 0x110 ? 34 : 26, r = -EIO;
    p[0] = 1;                                   /* the rate matters more than the quality */
    p[2] = k->format;
    p[3] = k->frame;
    put32(p + 4, k->m.interval);
    for (int round = 0; round < 2; round++) {
        while ((r = usb_control(d, 0x21, 0x01, 0x0100, c->iface, p, (u16)size)) == -EPIPE && size > 26) size = size == 48 ? 34 : 26; /* SET_CUR(probe) */
        if (r < 0) return r;
        u8 back[48] = {0};
        r = usb_control(d, 0xA1, 0x81, 0x0100, c->iface, back, (u16)size); /* GET_CUR(probe) */
        if (r < 0) return r;
        if (r < 26 || back[2] != k->format || back[3] != k->frame) return -EIO;
        size = r >= 48 ? 48 : r >= 34 ? 34 : 26;
        memcpy(p, back, sizeof p);
    }
    r = usb_control(d, 0x21, 0x01, 0x0200, c->iface, p, (u16)size); /* SET_CUR(commit) */
    if (r < 0) return r;
    c->room = MIN(MAX(le32(p + 18), k->bytes), LARGEST);
    return le32(p + 22);
}
static int begin(struct usb_cam *c) {
    struct usb_dev *d = c->usb;
    struct usb_ep *e = c->ep;
    const struct setting *s = NULL;
    i64 payload = negotiate(c, c->now);
    if (payload < 0) return (int)payload;
    for (int i = 0; i < c->settings; i++) {     /* the smallest one that is enough, else the largest one */
        const struct setting *t = &c->setting[i];
        if (!s || (s->load < payload ? t->load > s->load : t->load >= payload && t->load < s->load)) s = t;
    }
    const struct cameramode *m = &c->now->m;
    u32 least = m->width * m->height * 2u;
    c->room = CLAMP(c->room, least, LARGEST);
    for (int i = 0; i < FRAMES; i++) if (!(c->frame[i] = vmalloc(c->room))) { buffers_free(c); return -ENOMEM; }
    c->filling = 0;
    c->newest = -1;
    c->got = c->inside = c->odd = c->number = 0;
    c->id_bit = 2;
    c->bad = c->over = c->no_id = c->ends = false;
    c->payload = CLAMP((u32)MIN(payload, (i64)LARGEST), 2u, LARGEST);
    *e = (struct usb_ep){.dev = d, .got = packet, .arg = c, .type = c->bulk ? EP_BULK : EP_ISOCH, .addr = s->addr, .dci = (u8)((s->addr & 15) * 2 + 1), .mps = s->mps, .burst = s->burst, .mult = s->mult, .interval = s->interval, .len = c->bulk ? 16384 : s->load};
    int r = xhci_stream_open(e);
    if (!r && !c->bulk && (r = usb_control(d, 0x01, 11, s->number, c->iface, NULL, 0)) < 0) xhci_stream_close(e); /* SET_INTERFACE */
    if (r < 0) { buffers_free(c); return r; }
    xhci_stream_start(e);
    return 0;
}
static void end(struct usb_cam *c) {
    xhci_stream_close(c->ep);
    if (c->bulk) usb_control(c->usb, 0x02, 1, 0, c->ep->addr, NULL, 0); /* CLEAR_FEATURE(ENDPOINT_HALT) */
    else usb_control(c->usb, 0x01, 11, 0, c->iface, NULL, 0);           /* without a place on the wires it goes to sleep */
}
void cam_work(struct usb_dev *d) {
    for (struct usb_cam *c = d->cams; c; c = c->next) {
        if (!c->ask) continue;
        if (c->ask == ASK_START) c->answer = begin(c);
        else { end(c); c->answer = 0; }
        c->ask = ASK_NOTHING;
        wq_wake_all(&c->q);
    }
}
static int ask(struct usb_cam *c, u8 what) {    /* with the lock */
    if (c->gone) return -ENODEV;
    u64 f = irq_save();
    c->ask = what;
    xhci_kick(c->usb->hc);
    while (c->ask && !c->gone) wq_wait_io(&c->q, now_ns() + 1000 * MS);
    irq_restore(f);
    return c->gone ? -ENODEV : c->answer;
}

/* ---- programs ---- */
static struct view *view_of(struct file *f) { return f->priv == f->inode->priv ? NULL : f->priv; }
static void let_go(struct view *v) {            /* the last one switches the camera off */
    struct usb_cam *c = v->cam;
    mutex_lock(&c->lock);
    bool last = v->on && !--c->users;
    v->on = false;
    if (last) {
        ask(c, ASK_STOP);
        c->now = NULL;
        while (c->busy[0] | c->busy[1] | c->busy[2] | c->busy[3]) sleep_ns(MS);
        if (!c->gone) buffers_free(c);          /* else there may still be packets on their way: the last reference does it */
    }
    mutex_unlock(&c->lock);
}
static int same(const struct cameramode *a, const struct cameramode *b) { return a->format == b->format && a->width == b->width && a->height == b->height && a->interval == b->interval; }
static int start(struct file *f, const struct cameramode *m) {
    struct view *v = view_of(f);
    int i = (int)((struct usb_cam **)f->inode->priv - cams), r = -EINVAL;
    if (v && (v->cam->gone || cams[i] != v->cam)) return -ENODEV;
    if (!cams[i]) return -ENODEV;
    if (!v) {
        if (!(v = kzalloc(sizeof *v))) return -ENOMEM;
        v->cam = cams[i];
        v->cam->refs++;
        f->priv = v;
    }
    let_go(v);
    struct usb_cam *c = v->cam;
    mutex_lock(&c->lock);
    const struct choice *k = NULL;
    for (int n = 0; n < c->choices && !k; n++) if (same(&c->choice[n].m, m)) k = &c->choice[n];
    if (c->gone) r = -ENODEV;
    else if (k && c->users) r = same(&c->now->m, m) ? 0 : -EBUSY;
    else if (k) {
        c->now = k;
        r = ask(c, ASK_START);
        if (r) c->now = NULL;
    }
    if (!r && v->on) r = -EBUSY;                /* another thread was faster, with the same file */
    if (!r) { c->users++; v->on = true; v->seen = c->number; }
    mutex_unlock(&c->lock);
    return r;
}
static int next_picture(struct file *f, struct cameraframe *o) {
    struct view *v = view_of(f);
    if (!v || !v->on) return -EINVAL;
    struct usb_cam *c = v->cam;
    int r = 0;
    u64 end = now_ns() + 5000 * MS, fl = irq_save();
    while (!r && !c->gone && v->on && (c->number == v->seen || c->newest < 0)) r = f->flags & O_NONBLOCK ? -EAGAIN : wq_wait(&c->news, end);
    int i = c->newest;
    if (!r && !c->gone && !v->on) r = -EINVAL; /* another thread has closed it */
    if (!r && !c->gone) c->busy[i]++;
    irq_restore(fl);
    if (c->gone) return -ENODEV;
    if (r) return r == -ETIMEDOUT ? -EIO : r;
    o->length = c->length[i];
    o->when = c->when[i];
    o->number = c->number;
    if (o->length > o->room) r = -EMSGSIZE;
    else { v->seen = c->number; if (copy_to_user((void *)o->to, c->frame[i], o->length)) r = -EFAULT; }
    c->busy[i]--;
    return r;
}
static int cam_poll(struct file *f) { struct view *v = view_of(f); return v && v->on && (v->cam->gone || v->cam->number != v->seen) ? POLLIN : 0; }
static void cam_release(struct file *f) {
    struct view *v = view_of(f);
    if (!v) return;
    let_go(v);
    put(v->cam);
    kfree(v);
}
static const struct file_ops cam_ops = {.poll = cam_poll, .release = cam_release};

int camera_info(u32 i, struct camerainfo *o) {
    struct usb_cam *c = i < CAMERAS ? cams[i] : NULL;
    memset(o, 0, sizeof *o);
    if (i >= CAMERAS) return -EINVAL;
    if (!c) return 0;
    o->present = 1;
    o->running = c->users != 0;
    o->modes = (u32)c->choices;
    strlcpy(o->name, c->name, sizeof o->name);
    strlcpy(o->id, c->id, sizeof o->id);
    return 0;
}
int camera_mode(u32 i, u32 n, struct cameramode *o) {
    struct usb_cam *c = i < CAMERAS ? cams[i] : NULL;
    if (!c) return -ENODEV;
    if (n >= (u32)c->choices) return -EINVAL;
    *o = c->choice[n].m;
    return 0;
}
int camera_start(struct file *f, const struct cameramode *m) { return f->ops == &cam_ops ? start(f, m) : -ENOTTY; }
int camera_frame(struct file *f, struct cameraframe *o) { return f->ops == &cam_ops ? next_picture(f, o) : -ENOTTY; }
void camera_init(void) {
    static const char *const names[CAMERAS] = {"camera0", "camera1", "camera2", "camera3"};
    for (int i = 0; i < CAMERAS; i++) devfs_add(names[i], &cam_ops, &cams[i], 0444);
}

/* ---- what the device says about itself ---- */
#define EACH(t, c, n) (u32 i_ = 0; i_ + 2 <= (n) && (c)[i_] >= 2 && i_ + (c)[i_] <= (n) && ((t) = (c) + i_); i_ += (c)[i_])
bool cam_there(const u8 *c, u32 n) {
    const u8 *t;
    for EACH(t, c, n) if (t[1] == 4 && t[0] >= 9 && t[5] == 14 && t[6] == 2) return true;
    return false;
}
static u32 kind_of(const u8 *guid) {
    static const u8 rest[12] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71};
    return memcmp(guid + 4, rest, 12) ? 0 : !memcmp(guid, "YUY2", 4) ? CAMERA_YUY2 : !memcmp(guid, "NV12", 4) ? CAMERA_NV12 : 0;
}
static void add_choice(struct usb_cam *c, const u8 *t, u8 format, u32 kind, u32 interval) {
    u32 w = le16(t + 5), h = le16(t + 7);
    if (!interval || interval > 100000000 || !w || !h || w > 8192 || h > 8192 || w % 2 || h % 2 || c->choices == MODES) return;
    c->choice[c->choices++] = (struct choice){{kind, (u16)w, (u16)h, interval}, le32(t + 17), format, t[3]};
}
/* One interface that sends pictures, with all its settings. */
static void read_streaming(struct usb_cam *c, u32 speed, const u8 *conf, u32 n) {
    const u8 *t;
    u8 format = 0, setting = 0;
    u32 kind = 0;
    bool ours = false;
    struct setting *last = NULL;
    for EACH(t, conf, n) {
        if (t[1] == 4 && t[0] >= 9) { ours = t[2] == c->iface && t[5] == 14 && t[6] == 2; setting = t[3]; last = NULL; kind = 0; continue; }
        if (!ours) continue;
        if (t[1] == 0x24 && !setting && t[0] >= 4) {
            if (t[2] == 4 && t[0] >= 22) { format = t[3]; kind = kind_of(t + 5); }
            else if (t[2] == 6) { format = t[3]; kind = CAMERA_JPEG; }
            else if (t[2] == 16 || t[2] == 18 || t[2] == 10 || t[2] == 12) kind = 0; /* H.264 and others */
            else if (((t[2] == 5 && kind && kind != CAMERA_JPEG) || (t[2] == 7 && kind == CAMERA_JPEG)) && t[0] >= 26) {
                u32 count = t[25], had = (u32)c->choices;
                for (u32 i = 0; i < count && 30 + i * 4 <= t[0]; i++) add_choice(c, t, format, kind, le32(t + 26 + i * 4));
                if (!count && t[0] >= 38) { add_choice(c, t, format, kind, le32(t + 26)); if (le32(t + 30) != le32(t + 26)) add_choice(c, t, format, kind, le32(t + 30)); }
                if ((u32)c->choices == had) add_choice(c, t, format, kind, le32(t + 21));
            }
        } else if (t[1] == 0x30 && t[0] >= 6 && last) {
            last->burst = MIN(t[2], 15);
            if (!c->bulk) {
                last->mult = MIN(t[3] & 3, 2);
                u32 most = last->mps * (last->burst + 1u) * (last->mult + 1u), says = le16(t + 4);
                last->load = says && says < most ? says : most;
            }
            last = NULL;
        } else if (t[1] == 5 && t[0] >= 7 && t[2] & 0x80 && t[2] & 15 && c->settings < SETTINGS) {
            u32 size = le16(t + 4), type = t[3] & 3, every = MIN(MAX(t[6], 1), 16);
            last = NULL;
            if (!(size & 0x7FF) || (type != EP_ISOCH && type != EP_BULK) || (type == EP_BULK && setting)) continue;
            if (c->settings && (type == EP_BULK) != c->bulk) continue;
            c->bulk = type == EP_BULK;
            struct setting *s = last = &c->setting[c->settings++];
            *s = (struct setting){.number = setting, .addr = t[2], .mps = (u16)MIN(size & 0x7FF, 1024u)};
            if (!c->bulk) {
                if (speed == USB_HIGH) s->burst = (u8)MIN(size >> 11 & 3, 2u);
                s->interval = (u8)(speed >= USB_HIGH ? every - 1 : MIN(every + 2, 15u)); /* powers of two of 125 us */
            }
            s->load = s->mps * (s->burst + 1u);
        }
    }
}
int cam_attach(struct usb_dev *d, const u8 *conf, u32 n) {
    const u8 *t;
    u16 version = 0x100;
    int count = 0;
    bool control = false;
    for EACH(t, conf, n) {
        if (t[1] == 4 && t[0] >= 9) control = t[5] == 14 && t[6] == 1;
        if (control && t[1] == 0x24 && t[0] >= 12 && t[2] == 1) version = le16(t + 3);
        if (t[1] != 4 || t[0] < 9 || t[5] != 14 || t[6] != 2 || t[3] || d->neps == USB_EPS) continue;
        int i = 0;
        while (i < CAMERAS && cams[i]) i++;
        struct usb_cam *c = i < CAMERAS ? kzalloc(sizeof *c) : NULL;
        if (!c) break;
        c->usb = d;
        c->iface = t[2];
        c->index = i;
        c->version = version;
        c->refs = 1;
        read_streaming(c, d->speed, conf, n);
        if (!c->choices || !c->settings) { kfree(c); continue; } /* for example the one that sees warmth, to know its user */
        char *name = c->name;
        usb_text(d, d->product_text, name, sizeof c->name);
        if (!*name) strlcpy(name, "USB camera", sizeof c->name);
        if (count) { size_t l = MIN(strlen(name), sizeof c->name - 5); snprintf(name + l, 5, " (%d)", count + 1); }
        snprintf(c->id, sizeof c->id, "%04x:%04x-%s-%u", d->vendor, d->product, usb_place(d), c->iface);
        usb_control(d, 0x01, 11, 0, c->iface, NULL, 0);
        c->ep = &d->ep[d->neps++];
        *c->ep = (struct usb_ep){.dev = d};
        c->next = d->cams;
        d->cams = c;
        cams[i] = c;
        count++;
        klog("camera%d: %s, %d ways to take a picture%s\n", i, c->name, c->choices, c->bulk ? ", bulk" : "");
    }
    return count;
}
void cam_detach(struct usb_dev *d) {
    u64 f = irq_save();
    for (struct usb_cam *c = d->cams; c; c = c->next) {
        c->gone = true;
        cams[c->index] = NULL;
        wq_wake_all(&c->q);
        wq_wake_all(&c->news);
    }
    irq_restore(f);
    poll_notify();
}
void cam_closed(struct usb_cam *c) { while (c) { struct usb_cam *n = c->next; put(c); c = n; } }
