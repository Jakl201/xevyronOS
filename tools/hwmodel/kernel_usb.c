/* What only the USB driver needs of the kernel. dmar.c is tested here as well, because no virtual machine starts that way. */
#include "kernel.h"
#include <usb.h>
#include <vfs.h>
#include <ipc.h>

static struct { void (*key)(int code, int down); void (*mouse)(const struct mouse_event *e); } input;
API int shim_keyboards, shim_mice;
API void shim_extra(void *callbacks) { memcpy(&input, callbacks, sizeof input); }

static struct pci_dev card = {.cls = 0x0C, .sub = 3, .prog = 0x30};
struct pci_dev *pci_devs = &card;
u64 pci_bar(struct pci_dev *d, int i, u64 *size) { if (size) model.wrong("the size of the registers is asked for while the firmware uses them"); return i ? 0 : 0x6001120000ull; }
void pci_enable(struct pci_dev *d) { (void)d; }
int pci_msi(struct pci_dev *d, irq_fn fn, void *arg, const char *name) { if (!shim_msi) return -1; handler = fn; handler_arg = arg; return 0x40; }
void *vmm_map_mmio(phys_t pa, size_t size, u64 cache) { return (void *)(pa >> 32 ? REGS : REGS + pa); }
static struct acpi_sdt *dmar;
struct acpi_sdt *acpi_find(const char *sig) { return memcmp(sig, "DMAR", 4) ? NULL : dmar; }
API void shim_remapping(void *table) { dmar = table; iommu_off(); }

static bool caps;
void input_key_held(int code, bool down) { if (code == KEY_CAPS && down) caps = !caps; input.key(code, down); }
void input_mouse(const struct mouse_event *e) { input.mouse(e); }
bool input_caps(void) { return caps; }
void input_present(int k, int m) { shim_keyboards += k; shim_mice += m; }

u32 bsp_apic = 5;

/* Sticks: instead of volumes there is one program that reads and writes blocks when the scene asks for it. */
struct blockdev *blockdevs;
API int shim_disks;
API int shim_ticks;
API u8 shim_data[1 << 20];
API struct { i32 op, result, done; u32 n; u64 lba; char name[16]; } shim_job; /* op: 1 read, 2 write, 3 flush, 4 eject */
static struct waitq jobs;
void blockdev_register(struct blockdev *d) {
    d->next = blockdevs;
    blockdevs = d;
    shim_disks++;
    klog("disk: %s “%s” no. %s, %lu sectors, blocks of %u%s\n", d->name, d->model, d->serial, d->sectors, d->block, d->readonly ? ", read-only" : "");
}
void blockdev_remove(struct blockdev *d) {
    for (struct blockdev **p = &blockdevs; *p; p = &(*p)->next) if (*p == d) { *p = d->next; break; }
    d->gone = true;
    shim_disks--;
    klog("disk: %s has gone\n", d->name);
    if (!d->users) kfree(d);
}
void volumes_tick(struct blockdev *d) { shim_ticks++; }
static void program(void *arg) {
    for (;;) {
        while (!shim_job.op) wq_wait_io(&jobs, FOREVER);
        struct blockdev *d = blockdevs;
        while (d && strcmp(d->name, shim_job.name)) d = d->next;
        int op = shim_job.op;
        shim_job.op = 0;
        if (!d) { shim_job.result = -ENOENT; shim_job.done++; continue; }
        d->users++;
        shim_job.result = op < 3 ? d->rw(d, shim_job.lba, shim_job.n, shim_data, op == 2) : op == 3 ? d->flush(d) : 0;
        if (op == 4) d->eject(d);
        if (!--d->users && d->gone) kfree(d);
        shim_job.done++;
    }
}
API void shim_post(void) { static bool begun; if (!begun) { begun = true; kthread_create("program", program, NULL); } wq_wake_all(&jobs); }

/* Cameras: three programs that look at them. A picture tells which one it is and how long, and what its bytes have to be. */
struct waitq poll_waitq;
int wq_wait(struct waitq *q, u64 deadline) { return wq_wait_io(q, deadline); }
int copy_to_user(void *udst, const void *src, size_t n) { memcpy(udst, src, n); return 0; }
extern int shim_heap;
static u8 large[12][700 << 10] __attribute__((aligned(4096)));
static bool taken[12];
void *vmalloc(size_t n) {
    for (int i = 0; i < 12; i++) if (!taken[i] && n <= sizeof large[i]) { taken[i] = true; shim_heap++; memset(large[i], 0xA5, sizeof large[i]); return large[i]; }
    return NULL;
}
void vfree(void *p) { if (p) { int i = (int)(((u8 *)p - large[0]) / (int)sizeof large[0]); if (!taken[i]) model.wrong("a buffer is freed twice"); taken[i] = false; shim_heap--; } }
static struct { const struct file_ops *ops; struct inode node; } seen[4];
int devfs_add(const char *name, const struct file_ops *ops, void *priv, u32 mode) { int i = name[6] - '0'; seen[i].ops = ops; seen[i].node.priv = priv; return 0; }
API struct { i32 op, result, done, wrong; u32 camera, mode, length, number, count; } shim_view[3]; /* op: 1 begin, 2 one picture, 3 close, 4 one if there is one, 5 look until something happens; wrong: pictures with mistakes */
static u8 shown[3][700 << 10];
static struct waitq looks;
static int look(int me, struct file *f, bool now) {
    struct cameraframe o = {.to = (u64)shown[me], .room = sizeof shown[me]};
    f->flags = now ? O_NONBLOCK : 0;
    int r = camera_frame(f, &o);
    if (r) return r;
    const u8 *b = shown[me];
    u32 l;
    memcpy(&l, b + 4, 4);
    bool good = l == o.length;
    for (u32 i = 8; good && i < l; i++) good = b[i] == (u8)(i * 7 + b[3] + i / 256);
    shim_view[me].wrong += !good;
    shim_view[me].length = o.length;
    shim_view[me].number = o.number;
    shim_view[me].count++;
    return 0;
}
static void viewer(void *arg) {
    int me = (int)(u64)arg, r = 0;
    struct file f = {0};
    for (;;) {
        while (!shim_view[me].op) wq_wait_io(&looks, FOREVER);
        int op = shim_view[me].op;
        if (op == 1) {
            struct cameramode m;
            if (!f.ops) { f = (struct file){.ops = seen[shim_view[me].camera].ops, .inode = &seen[shim_view[me].camera].node}; f.priv = f.inode->priv; }
            if (!(r = camera_mode(shim_view[me].camera, shim_view[me].mode, &m))) r = camera_start(&f, &m);
        } else if (op == 3) { if (f.ops) f.ops->release(&f); f.ops = NULL; r = 0; }
        else if (op == 5) { while (!(r = look(me, &f, false)) && shim_view[me].op == 5) {} }
        else r = look(me, &f, op == 4);
        shim_view[me].result = r;
        if (shim_view[me].op == op) shim_view[me].op = 0;
        shim_view[me].done++;
    }
}
API void shim_look(void) { static bool begun; for (int i = 0; i < 3 && !begun; i++) kthread_create("viewer", viewer, (void *)(u64)i); begun = true; wq_wake_all(&looks); }
API int shim_cameras(int i, struct camerainfo *o) { return camera_info((u32)i, o); }
API int shim_mode(int i, int n, struct cameramode *o) { return camera_mode((u32)i, (u32)n, o); }

API void shim_run(void) { camera_init(); xhci_init(); drive(); }
API void shim_stop(void) { usb_stop(); }
