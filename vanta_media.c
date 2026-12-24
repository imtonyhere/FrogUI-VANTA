/* VANTA Media Hub: which files each tab lists, and picture scaling. */
#include "vanta_media.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

const char *const *vm_sources(int tab) {
    static const char *const sources[VM_TABS][5] = {
        {"roms/music", "roms/audio", "Music", NULL},
        {"roms/videos", "roms/video", "Movie", NULL},
        {"roms/images", "roms/photos", "Photo", NULL},
        {"roms/Ebook", "roms/ebooks", "roms/epub/books", "Ebook", NULL}
    };
    return sources[tab >= 0 && tab < VM_TABS ? tab : 0];
}

int vm_wanted(int tab, const char *name) {
    /* what FrogUI's own media apps are given */
    static const char *const exts[VM_TABS][16] = {
        {"mp3", "m4a", "aac", "wav", "flac", "ogg", "opus", NULL},
        {"mp4", "mkv", "avi", "mov", "m4v", "mpg", "mpeg", "ts", "webm", "wmv",
         NULL},
        {"jpg", "jpe", "jpeg", "png", "bmp", "gif", "tga", "targa", "ico",
         "webp", "tif", "tiff", NULL},
        {"epub", "pdf", "mobi", NULL}
    };
    const char *dot = name ? strrchr(name, '.') : NULL;
    if (tab < 0 || tab >= VM_TABS || !dot || name[0] == '.') return 0;
    for (int i = 0; exts[tab][i]; i++)
        if (!strcasecmp(dot + 1, exts[tab][i])) return 1;
    return 0;
}

void vm_extension(const char *name, char *out, size_t size) {
    const char *slash = strrchr(name, '/');
    const char *dot = strrchr(slash ? slash + 1 : name, '.');
    size_t n = 0;
    if (dot)
        for (dot++; dot[n] && n + 1 < size; n++)
            out[n] = (char)toupper((unsigned char)dot[n]);
    if (size) out[n] = '\0';
}

void vm_subtitle(int tab, const char *name, int is_dir, char *out, size_t size) {
    static const char *const kind[VM_TABS] = {"audio", "video", "picture", "book"};
    char ext[16];
    if (is_dir) {
        snprintf(out, size, "Folder");
        return;
    }
    vm_extension(name, ext, sizeof ext);
    snprintf(out, size, "%s %s", ext,
             kind[tab >= 0 && tab < VM_TABS ? tab : 0]);
}

static void add_folder(VmList *list, int tab, const char *folder) {
    DIR *dir = opendir(folder);
    struct dirent *e;
    if (!dir) return;
    while ((e = readdir(dir)) != NULL) {
        char path[VM_PATH];
        struct stat st;
        if (e->d_name[0] == '.') continue;
        int n = snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
        if (n < 0 || n >= (int)sizeof path) continue;
        int is_dir;
#ifdef DT_DIR
        if (e->d_type == DT_DIR) is_dir = 1;
        else if (e->d_type == DT_REG) is_dir = 0;
        else
#endif
        {
            if (stat(path, &st) != 0) continue;
            is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        }
        if (!is_dir && !vm_wanted(tab, e->d_name)) continue;
        if (list->count == list->cap) {
            int cap = list->cap ? list->cap * 2 : 64;
            VmItem *items = realloc(list->items, (size_t)cap * sizeof *items);
            if (!items) break;
            list->items = items;
            list->cap = cap;
        }
        char *copy = strdup(path);
        if (!copy) break;
        list->items[list->count].path = copy;
        list->items[list->count++].is_dir = is_dir;
    }
    closedir(dir);
}

static int compare(const void *a, const void *b) {
    const VmItem *x = a, *y = b;
    if (x->is_dir != y->is_dir) return y->is_dir - x->is_dir;
    int order = strcasecmp(strrchr(x->path, '/') + 1, strrchr(y->path, '/') + 1);
    return order ? order : strcmp(x->path, y->path);
}

void vm_free(VmList *list) {
    for (int i = 0; i < list->count; i++) free(list->items[i].path);
    free(list->items);
    memset(list, 0, sizeof *list);
}

static void source_path(char *out, size_t size, const char *source,
                        const char *roms, const char *card) {
    if (!strncmp(source, "roms/", 5))
        snprintf(out, size, "%s/%s", roms, source + 5);
    else
        snprintf(out, size, "%s/%s", card, source);
}

void vm_scan(VmList *list, int tab, const char *roms, const char *card,
             const char *folder) {
    vm_free(list);
    if (folder && folder[0]) {
        add_folder(list, tab, folder);
    } else {
        for (const char *const *s = vm_sources(tab); *s; s++) {
            char path[VM_PATH];
            source_path(path, sizeof path, *s, roms, card);
            add_folder(list, tab, path);
        }
    }
    if (list->count > 1)
        qsort(list->items, (size_t)list->count, sizeof *list->items, compare);
}

int vm_find(const VmList *list, const char *path) {
    for (int i = 0; i < list->count; i++)
        if (!strcmp(list->items[i].path, path)) return i;
    return -1;
}

int vm_inside(int tab, const char *roms, const char *card, const char *folder) {
    if (!folder || strstr(folder, "/..")) return 0;
    for (const char *const *s = vm_sources(tab); *s; s++) {
        char root[VM_PATH];
        source_path(root, sizeof root, *s, roms, card);
        size_t n = strlen(root);
        if (!strncmp(folder, root, n) && folder[n] == '/' && folder[n + 1])
            return 1;
    }
    return 0;
}

void vm_parent(int tab, const char *roms, const char *card, const char *folder,
               char *out, size_t size) {
    char up[VM_PATH];
    snprintf(up, sizeof up, "%s", folder);
    char *slash = strrchr(up, '/');
    if (slash) *slash = '\0';
    snprintf(out, size, "%s", vm_inside(tab, roms, card, up) ? up : "");
}

static uint64_t hash_of(const char *path) {
    uint64_t hash = 1469598103934665603ULL;
    for (const char *p = path; *p; p++)
        hash = (hash ^ (unsigned char)*p) * 1099511628211ULL;
    return hash ? hash : 1;
}

int vm_has_failed(const VmFailed *failed, const char *path) {
    uint64_t hash = hash_of(path);
    for (int i = 0; i < VM_FAILED; i++)
        if (failed->hash[i] == hash) return failed->why[i];
    return 0;
}

void vm_add_failed(VmFailed *failed, const char *path, int why) {
    if (vm_has_failed(failed, path)) return;
    failed->hash[failed->next] = hash_of(path);
    failed->why[failed->next] = (uint8_t)why;
    failed->next = (failed->next + 1) % VM_FAILED;
}

uint16_t *vm_thumb_get(VmThumbs *thumbs, const char *path) {
    uint64_t hash = hash_of(path);
    for (int i = 0; i < VM_THUMBS; i++)
        if (thumbs->hash[i] == hash) {
            thumbs->used[i] = ++thumbs->clock;
            return thumbs->px[i];
        }
    return NULL;
}

uint16_t *vm_thumb_put(VmThumbs *thumbs, const char *path) {
    uint16_t *held = vm_thumb_get(thumbs, path);
    if (held) return held;
    int oldest = 0;
    for (int i = 1; i < VM_THUMBS; i++)
        if (thumbs->used[i] < thumbs->used[oldest]) oldest = i;
    thumbs->hash[oldest] = hash_of(path);
    thumbs->used[oldest] = ++thumbs->clock;
    return thumbs->px[oldest];
}

static uint32_t big16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t big32(const uint8_t *p) { return big16(p) << 16 | big16(p + 2); }
static uint32_t little16(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }
static uint32_t little32(const uint8_t *p) {
    return little16(p + 2) << 16 | little16(p);
}

/* The first frame header of a JPEG, found the way the decoder finds it. */
static int jpeg_header(FILE *f, long long *w, long long *h, int *heavy) {
    if (fseek(f, 2, SEEK_SET)) return 0;
    for (;;) {
        uint8_t b[5];
        int marker;
        if (fgetc(f) != 0xff) return 0;
        do marker = fgetc(f); while (marker == 0xff);
        /* no frame before the picture data, or nothing to skip by */
        if (marker == EOF || marker == 0 || marker == 0x01 ||
            (marker >= 0xd0 && marker <= 0xda)) return 0;
        if (fread(b, 1, 2, f) != 2) return 0;
        long length = (long)big16(b);
        if (length < 2) return 0;
        if (marker >= 0xc0 && marker <= 0xc2) {
            if (fread(b, 1, 5, f) != 5) return 0;
            *h = big16(b + 1);
            *w = big16(b + 3);
            *heavy = marker == 0xc2;
            return 1;
        }
        if (marker >= 0xc3 && marker <= 0xcf && marker != 0xc4 && marker != 0xcc)
            return 0; /* a kind of JPEG that is not decoded */
        if (fseek(f, length - 2, SEEK_CUR)) return 0;
    }
}

static int picture_header(FILE *f, const char *name, long long *w, long long *h,
                          int *heavy) {
    uint8_t p[32] = {0};
    size_t n = fread(p, 1, sizeof p, f);
    *heavy = 0;
    if (n >= 3 && p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff)
        return jpeg_header(f, w, h, heavy);
    if (n >= 29 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8)) {
        if (memcmp(p + 12, "IHDR", 4) || p[24] > 8) return 0; /* 16 bit */
        *w = big32(p + 16);
        *h = big32(p + 20);
        *heavy = p[28] != 0;
        return 1;
    }
    if (n >= 10 && (!memcmp(p, "GIF87a", 6) || !memcmp(p, "GIF89a", 6))) {
        *w = little16(p + 6);
        *h = little16(p + 8);
        *heavy = 1;
        return 1;
    }
    if (n >= 26 && p[0] == 'B' && p[1] == 'M') {
        uint32_t header = little32(p + 14);
        if (header == 12) {
            *w = little16(p + 18);
            *h = little16(p + 20);
        } else if (header >= 40) {
            *w = (int32_t)little32(p + 18);
            *h = (int32_t)little32(p + 22);
            if (*h < 0) *h = -*h; /* stored top down */
        } else {
            return 0;
        }
        return 1;
    }
    /* TGA has no signature: the name, and header bytes that no other picture
     * format the decoder knows would pass */
    char ext[16];
    vm_extension(name, ext, sizeof ext);
    if (n < 18 || (strcmp(ext, "TGA") && strcmp(ext, "TARGA")) || p[1] > 1 ||
        !((p[2] >= 1 && p[2] <= 3) || (p[2] >= 9 && p[2] <= 11)) ||
        (p[16] != 8 && p[16] != 15 && p[16] != 16 && p[16] != 24 && p[16] != 32))
        return 0;
    *w = little16(p + 12);
    *h = little16(p + 14);
    return 1;
}

int vm_picture_check(const char *path, int *w, int *h) {
    struct stat st;
    long long width = 0, height = 0;
    int heavy = 0;
    *w = *h = 0;
    if (stat(path, &st) != 0) return VM_PIC_LATER;
    if (st.st_size > VM_MAX_BYTES) return VM_PIC_TOO_BIG;
    FILE *f = fopen(path, "rb");
    if (!f) return VM_PIC_LATER;
    int ok = picture_header(f, path, &width, &height, &heavy);
    fclose(f);
    if (!ok || width < 1 || height < 1) return VM_PIC_BAD;
    long long budget = heavy ? VM_MAX_PIXELS_HEAVY : VM_MAX_PIXELS;
    if (width > budget || height > budget || width * height > budget)
        return VM_PIC_TOO_BIG;
    *w = (int)width;
    *h = (int)height;
    return VM_PIC_OK;
}

int vm_error_is_permanent(const char *reason) {
    return !reason || (strcmp(reason, "outofmem") && strcmp(reason, "can't fopen"));
}

int vm_book_reader(const char *roms, const char *path, int have_ebook,
                   int have_froggy) {
    char ext[16], epubs[VM_PATH];
    vm_extension(path, ext, sizeof ext);
    int epub = !strcmp(ext, "EPUB");
    snprintf(epubs, sizeof epubs, "%s/epub/", roms);
    if (epub && have_froggy && !strncasecmp(path, epubs, strlen(epubs)))
        return VM_BOOK_FROGGY;
    if (have_ebook) return VM_BOOK_EBOOK;
    return epub && have_froggy ? VM_BOOK_FROGGY : VM_BOOK_NONE;
}

int vm_place_save(const char *file, int tab, const char *folder,
                  const char *focus) {
    FILE *f = fopen(file, "w");
    if (!f) return 0;
    int ok = fprintf(f, "%d\n%s\n%s\n", tab, folder, focus) > 0;
    return fclose(f) == 0 && ok;
}

/* One whole line, without its end. */
static int read_line(FILE *f, char *out) {
    char line[VM_PATH + 1];
    if (!fgets(line, sizeof line, f)) return 0;
    size_t n = strcspn(line, "\r\n");
    if (!line[n] || n >= VM_PATH) return 0; /* cut short, or too long */
    line[n] = '\0';
    memcpy(out, line, n + 1);
    return 1;
}

int vm_place_load(const char *file, int *tab, char *folder, char *focus) {
    char first[VM_PATH];
    FILE *f = fopen(file, "r");
    if (!f) return 0;
    int ok = read_line(f, first) && sscanf(first, "%d", tab) == 1 &&
             read_line(f, folder) && read_line(f, focus);
    fclose(f);
    return ok;
}

void vm_crop(int w, int h, int tw, int th, int *x, int *y, int *cw, int *ch) {
    *cw = w;
    *ch = h;
    if ((long long)w * th > (long long)h * tw) *cw = (int)((long long)h * tw / th);
    else *ch = (int)((long long)w * th / tw);
    if (*cw < 1) *cw = 1;
    if (*ch < 1) *ch = 1;
    *x = (w - *cw) / 2;
    *y = (h - *ch) / 2;
}

void vm_fit(int w, int h, int bw, int bh, int *fw, int *fh) {
    *fw = bw;
    *fh = bh;
    if ((long long)w * bh > (long long)h * bw) *fh = (int)((long long)h * bw / w);
    else *fw = (int)((long long)w * bh / h);
    if (*fw < 1) *fw = 1;
    if (*fh < 1) *fh = 1;
}

void vm_scale(const uint8_t *src, int channels, int src_w, int cx, int cy,
              int cw, int ch, uint16_t *dst, int stride, int dw, int dh,
              uint32_t under) {
    unsigned u[3] = {(under >> 16) & 255, (under >> 8) & 255, under & 255};
    for (int y = 0; y < dh; y++) {
        int y0 = cy + (int)((long long)y * ch / dh);
        int y1 = cy + (int)((long long)(y + 1) * ch / dh);
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; x++) {
            int x0 = cx + (int)((long long)x * cw / dw);
            int x1 = cx + (int)((long long)(x + 1) * cw / dw);
            if (x1 <= x0) x1 = x0 + 1;
            /* a box is at most 4096 x 4096 / 40: the sums fit in 32 bits */
            uint32_t sum[3] = {0, 0, 0}, n = 0;
            for (int sy = y0; sy < y1; sy++) {
                const uint8_t *p = src + ((size_t)sy * src_w + x0) * channels;
                for (int sx = x0; sx < x1; sx++, p += channels, n++) {
                    unsigned a = channels == 4 ? p[3] : 255;
                    for (int c = 0; c < 3; c++)
                        sum[c] += a == 255 ? p[c]
                                           : (p[c] * a + u[c] * (255 - a)) / 255;
                }
            }
            dst[(size_t)y * stride + x] =
                (uint16_t)((((sum[0] / n) >> 3) << 11) |
                           (((sum[1] / n) >> 2) << 5) | ((sum[2] / n) >> 3));
        }
    }
}
