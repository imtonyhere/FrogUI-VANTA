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
#define VM_MAX_PIXELS 4000000L
#define VM_MAX_PIXELS_HEAVY 2000000L /* GIF, progressive JPEG, interlaced PNG */
#define VM_THUMB_W 72
#define VM_THUMB_H 40
#define VM_THUMBS 40 /* thumbnails kept for the session */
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
/* Fill the list: one sub-folder, or (folder "") every source of the tab
 * merged. The roms/ sources lie below roms, the others below card. Folders
 * first, then by name; hidden files are left out. */
void vm_scan(VmList *list, int tab, const char *roms, const char *card,
             const char *folder);
void vm_free(VmList *list);
/* Place of this path in the list, or -1. */
int vm_find(const VmList *list, const char *path);
/* 1 if folder lies below one of the tab's sources. */
int vm_inside(int tab, const char *roms, const char *card, const char *folder);
/* One folder up; "" once that is a source, i.e. the top of the tab. */
void vm_parent(int tab, const char *roms, const char *card, const char *folder,
               char *out, size_t size);

/* Decided from the file's first bytes, before anything is decoded: only JPEG,
 * PNG, GIF, BMP and TGA, at most 8 MB and within the pixel budget. VM_PIC_LATER:
 * the file could not be read just now. */
enum { VM_PIC_OK, VM_PIC_TOO_BIG, VM_PIC_BAD, VM_PIC_LATER };
int vm_picture_check(const char *path, int *w, int *h);
/* 0 if a decoder's message only means "not now" (no memory, no file). */
int vm_error_is_permanent(const char *reason);

/* Pictures that are not to be tried again, and why (VM_PIC_TOO_BIG or
 * VM_PIC_BAD). */
typedef struct {
    uint64_t hash[VM_FAILED];
    uint8_t why[VM_FAILED];
    int next;
} VmFailed;
int vm_has_failed(const VmFailed *failed, const char *path); /* 0: not listed */
void vm_add_failed(VmFailed *failed, const char *path, int why);

/* The most recently shown thumbnails. */
typedef struct {
    uint64_t hash[VM_THUMBS]; /* 0: empty */
    unsigned used[VM_THUMBS], clock;
    uint16_t px[VM_THUMBS][VM_THUMB_W * VM_THUMB_H];
} VmThumbs;
uint16_t *vm_thumb_get(VmThumbs *thumbs, const char *path); /* NULL: not held */
/* A place for this path's pixels, dropping the one unused the longest. */
uint16_t *vm_thumb_put(VmThumbs *thumbs, const char *path);

/* Which reader opens a book: FroggyReader for the EPUBs in roms/epub (and for
 * any EPUB when the e-book reader is missing), else the e-book reader. */
enum { VM_BOOK_NONE, VM_BOOK_EBOOK, VM_BOOK_FROGGY };
int vm_book_reader(const char *roms, const char *path, int have_ebook,
                   int have_froggy);

/* Where the screen was: the tab, its sub-folder and the focused path. */
int vm_place_save(const char *file, int tab, const char *folder,
                  const char *focus); /* 1 if written */
/* 1 if the whole file was read; folder and focus hold VM_PATH bytes. */
int vm_place_load(const char *file, int *tab, char *folder, char *focus);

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
