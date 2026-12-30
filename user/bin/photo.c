/* photo: Take a photograph. photo [-c NUMBER] [-s WIDTHxHEIGHT] [-w SECONDS] FILE.jpg or FILE.bmp; photo -l lists the cameras */
#include <xev.h>

static struct cameramode list[128];
static const char *const kinds[] = {"?", "JPEG", "YUY2", "NV12"};

/* Cameras leave the Huffman tables out, because they are always those of the standard. Files should have them. */
static const u8 tables[] = {
    0xFF, 0xC4, 0x01, 0xA2,
    0x00, 0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    0x10, 0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D,
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xA1, 0x08, 0x23, 0x42, 0xB1, 0xC1, 0x15, 0x52, 0xD1, 0xF0,
    0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49,
    0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
    0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5,
    0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
    0xF9, 0xFA,
    0x01, 0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    0x11, 0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77,
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xA1, 0xB1, 0xC1, 0x09, 0x23, 0x33, 0x52, 0xF0,
    0x15, 0x62, 0x72, 0xD1, 0x0A, 0x16, 0x24, 0x34, 0xE1, 0x25, 0xF1, 0x17, 0x18, 0x19, 0x1A, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
    0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3,
    0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
    0xF9, 0xFA,
};
static bool has_tables(const u8 *b, u32 n) { /* before the picture itself begins */
    for (u32 i = 2; i + 4 <= n && b[i] == 0xFF && b[i + 1] != 0xDA; i += 2 + ((u32)b[i + 2] << 8 | b[i + 3])) if (b[i + 1] == 0xC4) return true;
    return false;
}
static void put(int fd, const void *b, size_t n, const char *name) {
    ssize_t r = write(fd, b, n);
    if (r != (ssize_t)n) die("photo: %s cannot be written%s%s", name, r < 0 ? ": " : "", r < 0 ? strerror((int)r) : "");
}
static u8 byte(int v) { return (u8)CLAMP(v, 0, 255); }
static void save_bmp(int fd, const u8 *b, const struct cameramode *m, const char *name) { /* what the other formats become */
    int w = m->width, h = m->height, row = (w * 3 + 3) & ~3;
    u8 *out = malloc((size_t)row * (size_t)h + 54);
    if (!out) die("photo: not enough memory");
    u32 head[13] = {(u32)(row * h) + 54, 0, 54, 40, (u32)w, (u32)h, 24 << 16 | 1, 0, (u32)(row * h), 3780, 3780, 0, 0};
    memset(out, 0, 54);
    out[0] = 'B';
    out[1] = 'M';
    memcpy(out + 2, head, sizeof head);
    for (int y = 0; y < h; y++) {
        u8 *o = out + 54 + (h - 1 - y) * row;
        for (int x = 0; x < w; x++, o += 3) {
            const u8 *p = m->format == CAMERA_YUY2 ? b + (y * w + (x & ~1)) * 2 : b + w * h + y / 2 * w + (x & ~1);
            int l = 298 * ((m->format == CAMERA_YUY2 ? p[(x & 1) * 2] : b[y * w + x]) - 16) + 128, cb = (m->format == CAMERA_YUY2 ? p[1] : p[0]) - 128, cr = (m->format == CAMERA_YUY2 ? p[3] : p[1]) - 128;
            o[0] = byte((l + 516 * cb) >> 8);
            o[1] = byte((l - 100 * cb - 208 * cr) >> 8);
            o[2] = byte((l + 409 * cr) >> 8);
        }
    }
    put(fd, out, (size_t)row * (size_t)h + 54, name);
    free(out);
}
static bool ends(const char *s, const char *with) { size_t a = strlen(s), b = strlen(with); return a >= b && !strcasecmp(s + a - b, with); }

int main(int argc, char **argv) {
    struct camerainfo in;
    int which = -1, w = 0, h = 0, after = 1, i = 1, found = 0;
    bool show = argc == 1;
    const char *x;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-l")) show = true;
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) which = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) after = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc && (x = strchr(argv[i + 1], 'x')) && (w = atoi(argv[i + 1])) > 0 && (h = atoi(x + 1)) > 0) i++;
        else die("usage: photo [-c CAMERA] [-s WIDTHxHEIGHT] [-w SECONDS] FILE.jpg\n       photo -l    lists the cameras");
    }
    for (int k = 0; k < CAMERA_COUNT; k++) {
        if (SC(camera, CAMERA_INFO, k, &in) || !in.present) continue;
        if (which < 0) which = k;
        found++;
        if (!show) continue;
        i64 n = MIN(SC(camera, CAMERA_MODES, k, list, ARRAY_LEN(list)), (i64)ARRAY_LEN(list));
        printf("%d: %s%s\n", k, in.name, in.running ? ", in use" : "");
        for (i64 q = 0; q < n; q++) printf("   %4dx%-4d %s, %u pictures a second\n", list[q].width, list[q].height, kinds[MIN(list[q].format, 3u)], (10000000 + list[q].interval / 2) / list[q].interval);
    }
    if (!found) die("photo: there is no camera");
    if (show) return 0;
    if (i + 1 != argc || after < 0 || after > 3600) die("usage: photo [-c CAMERA] [-s WIDTHxHEIGHT] [-w SECONDS] FILE.jpg");
    const char *name = argv[i];
    bool jpeg = ends(name, ".jpg") || ends(name, ".jpeg");
    if (!jpeg && !ends(name, ".bmp")) die("photo: the name has to end with .jpg or .bmp");
    if (which >= CAMERA_COUNT || SC(camera, CAMERA_INFO, which, &in) || !in.present) die("photo: there is no camera %d", which);
    i64 n = MIN(SC(camera, CAMERA_MODES, which, list, ARRAY_LEN(list)), (i64)ARRAY_LEN(list));
    const struct cameramode *best = NULL;
    for (i64 q = 0; q < n; q++) {               /* the largest one of the right kind, and of these the slowest: it has the most light */
        const struct cameramode *m = &list[q];
        if ((m->format == CAMERA_JPEG) != jpeg || (w && (m->width != w || m->height != h))) continue;
        int a = m->width * m->height, b = best ? best->width * best->height : 0;
        if (a > b || (a == b && m->interval > best->interval)) best = m;
    }
    if (!best) die(w ? "photo: %s does not make %s of this size; see photo -l" : "photo: %s does not make %s; see photo -l", in.name, jpeg ? "JPEG pictures" : "pictures for a .bmp");
    char path[24];
    snprintf(path, sizeof path, "/dev/camera%d", which);
    int fd = open(path, O_RDONLY);
    if (fd < 0) die("photo: %s: %s", path, fd == -EACCES ? "this program may not use the camera" : strerror(fd));
    i64 e = SC(camera, CAMERA_START, fd, best);
    if (e) die("photo: %s: %s", in.name, e == -EBUSY ? "another program uses it" : e == -ENOSPC ? "there is too much going on at this USB controller" : strerror((int)e));
    struct cameraframe f = {.room = 1 << 20};
    if (!(f.to = (u64)malloc(f.room))) die("photo: not enough memory");
    u64 first = 0;
    u32 got = 0;
    for (u64 end = clock_ns() + (u64)after * 1000000000ull; ; got++) { /* it needs a moment to get used to the light */
        while ((e = SC(camera, CAMERA_FRAME, fd, &f)) == -EMSGSIZE) { free((void *)f.to); f.room = f.length + f.length / 2; if (!(f.to = (u64)malloc(f.room))) die("photo: not enough memory"); }
        if (e) die("photo: %s: %s", in.name, e == -ENODEV ? "it has been pulled out" : e == -EIO ? "it sends no pictures" : strerror((int)e));
        if (!got) first = f.when;
        if (clock_ns() >= end) break;
    }
    close(fd);
    int out = open(name, O_WRONLY | O_CREAT | O_TRUNC);
    if (out < 0) die("photo: %s: %s", name, strerror(out));
    const u8 *b = (const u8 *)f.to;
    if (jpeg) {
        put(out, b, 2, name);
        if (!has_tables(b, f.length)) put(out, tables, sizeof tables, name);
        put(out, b + 2, f.length - 2, name);
    } else save_bmp(out, b, best, name);
    printf("%s, %dx%d", in.name, best->width, best->height);
    u32 tenths = got && f.when > first ? (u32)((u64)got * 10000000000ull / (f.when - first)) : 0;
    if (tenths) printf(", %u.%u pictures a second", tenths / 10, tenths % 10);
    printf("\n");
    return 0;
}
