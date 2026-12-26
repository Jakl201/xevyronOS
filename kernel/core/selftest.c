/* In-kernel tests, run at boot with the "selftest" option. */
#include <vfs.h>
#include <irq.h>
#include <ipc.h>
#include <klog.h>

static int failed;
#define CHECK(c) do { if (!(c)) { klog("selftest: FAILED %s:%d: %s\n", __func__, __LINE__, #c); failed++; } } while (0)

static void test_format(void) {
    char b[64];
    snprintf(b, sizeof b, "%5d|%-5d|%05d|%x|%s|%c|%lu", 42, 42, -42, 0xbeef, "hi", 'c', ~0ul);
    CHECK(!strcmp(b, "   42|42   |-0042|beef|hi|c|18446744073709551615"));
    CHECK(snprintf(b, 4, "abcdef") == 6 && !strcmp(b, "abc"));
    CHECK(strtol("-0x1F", NULL, 0) == -31);
    char o[] = "0123456789";
    memmove(o + 2, o, 8);
    CHECK(!strcmp(o, "0101234567"));
}
static void test_pmm(void) {
    u64 before = pmm_free_bytes();
    phys_t p[64];
    for (int i = 0; i < 64; i++) { p[i] = pmm_alloc(); CHECK(p[i]); *(u64 *)phys_to_virt(p[i]) = (u64)i; }
    for (int i = 0; i < 64; i++) CHECK(*(u64 *)phys_to_virt(p[i]) == (u64)i);
    for (int i = 0; i < 64; i++) pmm_free(p[i]);
    phys_t r = pmm_alloc_run(300, 16);
    CHECK(r && !(r & 0xFFFF));
    pmm_free_run(r, 300);
    CHECK(pmm_free_bytes() == before);
}
static void test_heap(void) {
    static u8 *p[500];
    u64 before = pmm_free_bytes();
    for (int round = 0; round < 4; round++) {
        for (int i = 0; i < 500; i++) { size_t n = (size_t)(i * 37 % 5000) + 1; p[i] = kmalloc(n); CHECK(p[i]); memset(p[i], i, n); }
        for (int i = 0; i < 500; i++) { size_t n = (size_t)(i * 37 % 5000) + 1; CHECK(p[i][0] == (u8)i && p[i][n - 1] == (u8)i); }
        for (int i = 0; i < 500; i += 2) kfree(p[i]);
        for (int i = 1; i < 500; i += 2) kfree(p[i]);
    }
    CHECK(before - pmm_free_bytes() < 64 * PAGE_SIZE);
    char *s = kstrdup("nova");
    s = krealloc(s, 9000);
    CHECK(!strcmp(s, "nova"));
    kfree(s);
}
static void test_vmm(void) {
    u8 *v = vmalloc(5 * PAGE_SIZE);
    CHECK(v);
    memset(v, 0x5A, 5 * PAGE_SIZE);
    CHECK(!vmm_lookup(kernel_pml4, (u64)v + 5 * PAGE_SIZE)); /* guard page */
    CHECK(*(u8 *)phys_to_virt(virt_to_phys(v + 5000)) == 0x5A);
    vfree(v);
    CHECK(!vmm_lookup(kernel_pml4, (u64)v));
    extern u8 __kernel_start[], __text_end[];
    CHECK(!(vmm_lookup(kernel_pml4, (u64)__kernel_start) & PTE_W));
    CHECK(!cpu.nx || (vmm_lookup(kernel_pml4, (u64)__text_end) & PTE_NX));
}
static void test_vmspace(void) {
    u64 before = pmm_free_bytes();
    struct vmspace *vs = vmspace_create();
    u64 a = vm_map_anon(vs, 0, 10 * PAGE_SIZE, VMA_R | VMA_W), b = vm_map_anon(vs, 0, PAGE_SIZE, VMA_R);
    CHECK(a && b >= a + 11 * PAGE_SIZE);
    CHECK(vm_fault(vs, a + 5000, 2));
    CHECK(!vm_fault(vs, b, 2));                     /* write to read-only */
    CHECK(!vm_fault(vs, a + 10 * PAGE_SIZE, 0));    /* outside */
    CHECK(vm_range_ok(vs, a, 10 * PAGE_SIZE, VMA_W) && !vm_range_ok(vs, a, 10 * PAGE_SIZE + 1, VMA_R));
    CHECK(!vm_range_ok(vs, HHDM_BASE, 8, VMA_R) && !vm_range_ok(vs, a, ~0ull - 4, VMA_R));
    CHECK(!vm_unmap(vs, a + 2 * PAGE_SIZE, PAGE_SIZE)); /* hole in the middle */
    CHECK(vm_range_ok(vs, a, 2 * PAGE_SIZE, VMA_W) && !vm_range_ok(vs, a, 3 * PAGE_SIZE, VMA_W));
    CHECK(!vm_map_anon(vs, a, PAGE_SIZE, VMA_R));       /* overlap refused */
    vmspace_destroy(vs);
    CHECK(before - pmm_free_bytes() <= 4 * PAGE_SIZE);
}
/* Many changes in a small area, compared with a table that says what every page has to be. */
static void test_mappings(void) {
    enum { N = 200 };
    static u8 is[N]; /* 0: nothing, otherwise the protection + 1 */
    u64 before = pmm_free_bytes(), base = 0x10000000;
    struct vmspace *vs = vmspace_create();
    int wrong = 0;
    memset(is, 0, sizeof is);
    for (int round = 0; round < 6000 && !wrong; round++) {
        u64 r = random_u64(), at = r % N, n = 1 + (r >> 8) % MIN(N - at, 1 + (r >> 16) % 24), a = base + at * PAGE_SIZE, len = n * PAGE_SIZE;
        u32 prot = (u32)(r >> 32) % 4;
        bool all = true, none = true;
        for (u64 i = at; i < at + n; i++) { all &= is[i] != 0; none &= !is[i]; }
        switch ((r >> 40) % 5) {
        case 0: wrong += !!vm_map_anon(vs, a, len, prot) != none; if (none) memset(is + at, (int)prot + 1, n); break;
        case 1: wrong += vm_map(vs, a, 1, len, prot, 7, NULL, 0, false) != (i64)a; memset(is + at, (int)prot + 1, n); break;
        case 2: wrong += vm_unmap(vs, a, len) != 0; memset(is + at, 0, n); break;
        case 3: wrong += !vm_protect(vs, a, len, prot) != all; if (all) memset(is + at, (int)prot + 1, n); break;
        case 4: wrong += vm_fault(vs, a, 2) != (is[at] && (is[at] - 1) & VMA_W); break;
        }
        u64 k = (r >> 48) % N;
        wrong += vm_range_ok(vs, base + k * PAGE_SIZE, 1, 0) != !!is[k] || (is[k] && vm_range_ok(vs, base + k * PAGE_SIZE, PAGE_SIZE, VMA_W) != !!((is[k] - 1) & VMA_W));
        if (round % 16 == 0) wrong += !vm_sound(vs);
    }
    CHECK(!wrong);
    /* A free place: the first one that is large enough, with a page between it and its neighbours */
    static u64 where[300];
    for (int i = 0; i < 300; i++) { where[i] = vm_map_anon(vs, 0, PAGE_SIZE, VMA_R); wrong += i && where[i] != where[i - 1] + 2 * PAGE_SIZE; }
    CHECK(!vm_unmap(vs, where[100], PAGE_SIZE) && !vm_unmap(vs, where[200], 3 * PAGE_SIZE));
    CHECK(vm_map_anon(vs, 0, 2 * PAGE_SIZE, VMA_R) == where[200] && vm_map_anon(vs, 0, PAGE_SIZE, VMA_R) == where[100] && vm_map_anon(vs, 0, PAGE_SIZE, VMA_R) == where[299] + 2 * PAGE_SIZE);
    /* The same against a plain walk, with mappings and holes of many sizes */
    static u8 used[4096];
    memset(used, 0, sizeof used);
    struct vmspace *w = vmspace_create();
    u64 low = vm_map_anon(w, 0, PAGE_SIZE, VMA_R);
    used[0] = 1;
    for (int round = 0; round < 3000 && !wrong; round++) {
        u64 r = random_u64(), n = 1 + (r >> 8) % 12, at = 0, free = 0;
        if (r % 3) { at = (r >> 16) % (N * 4); wrong += vm_unmap(w, low + at * PAGE_SIZE, n * PAGE_SIZE) != 0; memset(used + at, 0, n); continue; }
        for (at = 0; at < 4000; at++) { /* n free pages from here on, a free one in front of them unless they are the first, and one behind */
            if (at && used[at - 1]) continue;
            for (free = 0; free <= n && !used[at + free]; free++) {}
            if (free > n) break;
        }
        wrong += vm_map_anon(w, 0, n * PAGE_SIZE, VMA_R) != low + at * PAGE_SIZE;
        memset(used + at, 1, n);
    }
    CHECK(!wrong && vm_sound(w));
    vmspace_destroy(w);
    CHECK(!wrong && vm_sound(vs));
    vmspace_destroy(vs);
    CHECK(before - pmm_free_bytes() <= 16 * PAGE_SIZE);
}
static struct mutex mtx;
static struct waitq wq;
static volatile int counter, running;
static void worker(void *arg) {
    for (int i = 0; i < 100; i++) {
        mutex_lock(&mtx);
        int c = counter;
        if (i % 10 == 0) yield(); /* provoke lost updates if the mutex is broken */
        counter = c + 1;
        mutex_unlock(&mtx);
        if ((u64)arg & 1) yield();
    }
    running--;
    wq_wake_all(&wq);
}
static void test_threads(void) {
    running = 8;
    counter = 0;
    for (u64 i = 0; i < 8; i++) CHECK(kthread_create("test", worker, (void *)i));
    while (running) wq_wait(&wq, FOREVER);
    CHECK(counter == 800);
    u64 t = now_ns();
    sleep_ns(30000000);
    t = now_ns() - t;
    CHECK(t >= 30000000 && t < 200000000);
    CHECK(wq_wait(&wq, now_ns() + 5000000) == -ETIMEDOUT);
}
static void test_mouse(void) { /* movements that wait in the queue are joined; a press or a release keeps the place where it happened */
    static const struct { int buttons, x; } in[] = {{0, 10}, {0, 20}, {1, 20}, {1, 30}, {1, 40}, {0, 40}, {0, 50}, {0, 60}}, out[] = {{0, 20}, {1, 20}, {1, 40}, {0, 40}, {0, 60}};
    struct file *f;
    struct msg m;
    const struct mouse_event *e = (const void *)m.d;
    int id = port_create("", 0, &f), n = 0;
    if (id < 0) { CHECK(!"port"); return; }
    CHECK(!input_attach(f));
    for (u32 i = 0; i < ARRAY_LEN(in); i++) input_mouse(&(struct mouse_event){.buttons = in[i].buttons, .abs = 1, .ax = in[i].x});
    for (u32 i = 0; i < ARRAY_LEN(out); i++) CHECK(!port_recv(f, &m, 0) && m.type == MSG_INPUT_MOUSE && e->buttons == out[i].buttons && e->ax == out[i].x);
    CHECK(port_recv(f, &m, 0) == -EAGAIN);
    u32 when[2] = {0};
    for (int i = 0; i < 2; i++) { if (i) sleep_ns(20000000); input_mouse(&(struct mouse_event){.buttons = 1 - i}); }
    for (int i = 0; i < 2; i++) if (!port_recv(f, &m, 0)) when[i] = e->ms;
    CHECK(when[1] - when[0] >= 19 && when[1] - when[0] < 1000); /* read at once, but they know when they happened */
    while (n < 1000 && !port_send(id, &(struct msg){.type = MSG_USER})) n++;
    input_mouse(&(struct mouse_event){.buttons = 1});
    input_mouse(&(struct mouse_event){.buttons = 0});
    for (int i = 0; i < n; i++) CHECK(!port_recv(f, &m, 0) && m.type == MSG_USER);
    for (int i = 0; i < 2; i++) CHECK(!port_recv(f, &m, 0) && m.type == MSG_INPUT_MOUSE && e->buttons == 1 - i); /* programs cannot fill the queue so far that a click gets lost */
    CHECK(port_recv(f, &m, 0) == -EAGAIN);
    file_put(f);
}
static void test_fs(const char *dir) {
    char path[64], buf[64];
    struct file *f;
    snprintf(path, sizeof path, "%s/selftest.dat", dir);
    vfs_unlink(path, false);
    CHECK(vfs_open(path, O_RDONLY, &f) == -ENOENT);
    if (vfs_open(path, O_RDWR | O_CREAT, &f)) { CHECK(!"create"); return; }
    for (int i = 0; i < 3000; i++) { int n = snprintf(buf, sizeof buf, "line %06d\n", i); CHECK(file_write(f, buf, (size_t)n) == n); }
    CHECK(file_seek(f, 12 * 1777, SEEK_SET) == 12 * 1777);
    CHECK(file_read(f, buf, 12) == 12 && !strncmp(buf, "line 001777\n", 12));
    file_put(f);
    struct stat st;
    CHECK(!vfs_stat(path, &st) && st.size == 36000);
    CHECK(!vfs_truncate(path, 12) && !vfs_stat(path, &st) && st.size == 12);
    char p2[64];
    snprintf(p2, sizeof p2, "%s/selftest.dir", dir);
    CHECK(!vfs_mkdir(p2) && vfs_mkdir(p2) == -EEXIST);
    strlcat(p2, "/moved", sizeof p2);
    CHECK(!vfs_rename(path, p2) && vfs_stat(path, &st) == -ENOENT && !vfs_stat(p2, &st));
    *strrchr(p2, '/') = 0;
    CHECK(vfs_unlink(p2, true) == -ENOTEMPTY);
    strlcat(p2, "/moved", sizeof p2);
    CHECK(!vfs_unlink(p2, false));
    *strrchr(p2, '/') = 0;
    CHECK(!vfs_unlink(p2, true));
    vfs_canon(path, "/a/b", "../c/./d//e/..");
    CHECK(!strcmp(path, "/a/c/d"));
}

int selftest_run(void) {
    static const struct { const char *name; void (*fn)(void); } tests[] = {
        {"format", test_format}, {"pmm", test_pmm}, {"heap", test_heap}, {"vmm", test_vmm}, {"vmspace", test_vmspace}, {"mappings", test_mappings}, {"threads", test_threads}, {"mouse", test_mouse},
    };
    for (u32 i = 0; i < ARRAY_LEN(tests); i++) {
        int before = failed;
        tests[i].fn();
        klog("selftest: %-8s %s\n", tests[i].name, failed == before ? "ok" : "FAILED");
    }
    int before = failed;
    test_fs("/tmp");
    klog("selftest: tmpfs    %s\n", failed == before ? "ok" : "FAILED");
    before = failed;
    test_fs("");
    klog("selftest: rootfs   %s\n", failed == before ? "ok" : "FAILED");
    return failed;
}
