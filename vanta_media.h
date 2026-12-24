/* VANTA Media Hub: the pure logic (which files each tab lists, names, the
 * merged folders, picture scaling). No FrogUI globals, so it can be
 * unit-tested off the device. */
#ifndef VANTA_MEDIA_H
#define VANTA_MEDIA_H

#include <stddef.h>
#include <stdint.h>

enum { VM_MUSIC, VM_VIDEO, VM_GALLERY, VM_BOOKS, VM_TABS };
#define VM_ROWS 5
#define VM_PATH 512
#define VM_MAX_BYTES (8L * 1024 * 1024) /* larger pictures are not decoded */
#define VM_MAX_SIDE 4096
#define VM_FAILED 128

typedef struct {
    char *path;
    int is_dir;
} VmItem;

typedef struct {
    VmItem *items;
    int count, cap;
} VmList;

/* The folders of a tab, below the card: NULL-ended. */
const char *const *vm_sources(int tab);
/* 1 if the tab lists a file of this name. */
int vm_wanted(int tab, const char *name);
/* "MP3 audio", "MP4 video", "JPG picture", "EPUB book"; "Folder". */
void vm_subtitle(int tab, const char *name, int is_dir, char *out, size_t size);
/* The extension in upper case, "" without one. */
void vm_extension(const char *name, char *out, size_t size);
/* Fill the list: one sub-folder, or (folder "") every source of the tab below
 * card merged. Folders first, then by name; hidden files are left out. */
void vm_scan(VmList *list, int tab, const char *card, const char *folder);
void vm_free(VmList *list);
/* Place of this path in the list, or -1. */
int vm_find(const VmList *list, const char *path);
/* 1 if folder lies below one of the tab's sources. */
int vm_inside(int tab, const char *card, const char *folder);
/* One folder up; "" once that is a source, i.e. the top of the tab. */
void vm_parent(int tab, const char *card, const char *folder, char *out,
               size_t size);

/* Pictures that could not be decoded, so they are not tried again. */
typedef struct {
    uint64_t hash[VM_FAILED];
    int next;
} VmFailed;
int vm_has_failed(const VmFailed *failed, const char *path);
void vm_add_failed(VmFailed *failed, const char *path);

/* The part of a w x h picture that fills tw x th (centred). */
void vm_crop(int w, int h, int tw, int th, int *x, int *y, int *cw, int *ch);
/* The size of a w x h picture fitted inside bw x bh. */
void vm_fit(int w, int h, int bw, int bh, int *fw, int *fh);
/* Average the cw x ch part at cx,cy of an RGB (channels 3) or RGBA (4) picture
 * src_w wide into dw x dh RGB565 pixels of dst (stride pixels per row). See-
 * through parts are laid over the colour under (0xRRGGBB). */
void vm_scale(const uint8_t *src, int channels, int src_w, int cx, int cy,
              int cw, int ch, uint16_t *dst, int stride, int dw, int dh,
              uint32_t under);

#endif
