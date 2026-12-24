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

void vm_scan(VmList *list, int tab, const char *card, const char *folder) {
    vm_free(list);
    if (folder && folder[0]) {
        add_folder(list, tab, folder);
    } else {
        for (const char *const *s = vm_sources(tab); *s; s++) {
            char path[VM_PATH];
            snprintf(path, sizeof path, "%s/%s", card, *s);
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

int vm_inside(int tab, const char *card, const char *folder) {
    if (!folder || strstr(folder, "/..")) return 0;
    for (const char *const *s = vm_sources(tab); *s; s++) {
        char root[VM_PATH];
        int n = snprintf(root, sizeof root, "%s/%s/", card, *s);
        if (n > 0 && n < (int)sizeof root && !strncmp(folder, root, (size_t)n) &&
            folder[n]) return 1;
    }
    return 0;
}

void vm_parent(int tab, const char *card, const char *folder, char *out,
               size_t size) {
    char up[VM_PATH];
    snprintf(up, sizeof up, "%s", folder);
    char *slash = strrchr(up, '/');
    if (slash) *slash = '\0';
    snprintf(out, size, "%s", vm_inside(tab, card, up) ? up : "");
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
        if (failed->hash[i] == hash) return 1;
    return 0;
}

void vm_add_failed(VmFailed *failed, const char *path) {
    if (vm_has_failed(failed, path)) return;
    failed->hash[failed->next] = hash_of(path);
    failed->next = (failed->next + 1) % VM_FAILED;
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
