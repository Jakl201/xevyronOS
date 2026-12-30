/* What only the driver for sound needs of the kernel: the PCI bus, registers of one and two bytes, and the files in /dev. The scene
 * is a program that opens, reads and writes them. pci.c is the real one. */
#include "kernel.h"
#include <vfs.h>

static struct {
    u32  (*cfg_read)(u32 address);
    void (*cfg_write)(u32 address, u32 v);
    void (*program)(void);
} outside;
API void shim_extra(void *callbacks) { memcpy(&outside, callbacks, sizeof outside); }
API u64 shim_bar;
static u32 cfg_address;
void outl(u16 port, u32 v) {
    if (port == 0xCF8) cfg_address = v;
    else if (port == 0xCFC) outside.cfg_write(cfg_address, v);
    else model.wrong("a strange port is written");
}
u32 inl(u16 port) {
    if (port == 0xCFC) return outside.cfg_read(cfg_address);
    model.wrong("a strange port is read");
    return ~0u;
}
/* the model sees the size of an access above the offset; 0 is four bytes */
static void turn(void) { irq_restore(irq_save()); }
u8   mmio_read8(const volatile void *p) { u8 v = (u8)model.read(((u64)p - REGS) | 1ull << 32); turn(); return v; }
u16  mmio_read16(const volatile void *p) { u16 v = (u16)model.read(((u64)p - REGS) | 2ull << 32); turn(); return v; }
void mmio_write8(volatile void *p, u8 v) { model.write(((u64)p - REGS) | 1ull << 32, v); turn(); }
void mmio_write16(volatile void *p, u16 v) { model.write(((u64)p - REGS) | 2ull << 32, v); turn(); }
u32 bsp_apic = 5;
int irq_alloc(irq_fn fn, void *arg, const char *name) { handler = fn; handler_arg = arg; return 0x47; }
void *vmm_map_mmio(phys_t pa, size_t size, u64 cache) {
    if (pa != shim_bar || size > 0x4000) model.wrong("something else than the registers is mapped");
    return (void *)(REGS + (pa - shim_bar));
}
void *vmalloc(size_t n) { return kmalloc(n); }
void vfree(void *p) { kfree(p); }
struct waitq poll_waitq;
int wq_wait(struct waitq *q, u64 deadline) { return wq_wait_io(q, deadline); }

/* ---- files ---- */
static struct { const char *name; const struct file_ops *ops; u32 mode; } dev[4];
static struct file files[8];
int devfs_add(const char *name, const struct file_ops *ops, void *priv, u32 mode) {
    for (int i = 0; i < 4; i++) if (!dev[i].name) { dev[i].name = name; dev[i].ops = ops; dev[i].mode = mode; return 0; }
    return -ENOSPC;
}
API int shim_open(const char *name, int flags) {
    for (int i = 0; i < 4; i++) for (int k = 0; dev[i].name && !strcmp(dev[i].name, name) && k < 8; k++) if (!files[k].ops) { files[k] = (struct file){.ops = dev[i].ops, .flags = (u32)flags}; return k; }
    return -ENOENT;
}
API i64 shim_read(int k, u8 *b, u64 n) { return files[k].ops->read(&files[k], b, n); }
API i64 shim_write(int k, const u8 *b, u64 n) { return files[k].ops->write(&files[k], b, n); }
API i64 shim_ready(int k) { return files[k].ops->ready(&files[k]); }
API int shim_poll(int k) { u64 fl = irq_save(); int r = files[k].ops->poll(&files[k]); irq_restore(fl); return r; } /* the kernel asks with interrupts off */
API void shim_close(int k) { files[k].ops->release(&files[k]); files[k].ops = NULL; }
API void shim_sleep(u64 ns) { sleep_ns(ns); }
API void shim_info(struct audioinfo *o, struct audioinput *i) { audio_info(o); audio_input(i); }
API void shim_run(void) { pci_init(); hda_init(); outside.program(); drive(); }
