/* Unit test for vanta_media.c (cross-compile with -EL -static, run under
 * qemu-mipsel; or any host compiler). Makes its own folders in /tmp. */
#include "../vanta_media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

static int checks, failures;
#define EQ(a, b) do { long x_ = (long)(a), y_ = (long)(b); checks++; \
    if (x_ != y_) { failures++; \
        printf("FAIL line %d: %s = %ld, wanted %ld\n", __LINE__, #a, x_, y_); } \
} while (0)
#define STR(a, b) do { checks++; if (strcmp((a), (b))) { failures++; \
    printf("FAIL line %d: \"%s\", wanted \"%s\"\n", __LINE__, (a), (b)); } } while (0)

static char card[64];

static void make(const char *rel, int dir) {
    char path[VM_PATH];
    snprintf(path, sizeof path, "%s/%s", card, rel);
    if (dir) {
        mkdir(path, 0755);
    } else {
        FILE *f = fopen(path, "w");
        if (f) fclose(f);
    }
}

static const char *below(const VmList *list, int i) {
    return i < list->count ? list->items[i].path + strlen(card) + 1 : "(none)";
}

static void put(const char *rel, const void *bytes, size_t n) {
    char path[VM_PATH];
    snprintf(path, sizeof path, "%s/%s", card, rel);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(bytes, 1, n, f);
    fclose(f);
}

static int check(const char *rel, const void *bytes, size_t n) {
    char path[VM_PATH];
    int w, h;
    put(rel, bytes, n);
    snprintf(path, sizeof path, "%s/%s", card, rel);
    return vm_picture_check(path, &w, &h);
}

static int png(int w, int h, int depth, int interlace) {
    uint8_t p[33] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13,
                     'I', 'H', 'D', 'R'};
    p[18] = w >> 8; p[19] = w; p[22] = h >> 8; p[23] = h;
    p[24] = depth; p[25] = 2; p[28] = interlace;
    return check("a.png", p, sizeof p);
}

/* sof: 0xc0 baseline, 0xc2 progressive; an APP1 block of `pad` bytes first */
static int jpeg(int sof, int w, int h, int pad) {
    static uint8_t p[70000];
    size_t n = 0;
    p[n++] = 0xff; p[n++] = 0xd8; p[n++] = 0xff; p[n++] = 0xe1;
    p[n++] = (pad + 2) >> 8; p[n++] = (pad + 2) & 255;
    memset(p + n, 0xc2, (size_t)pad); /* must be skipped, not read */
    n += (size_t)pad;
    uint8_t frame[] = {0xff, sof, 0, 17, 8, h >> 8, h, w >> 8, w, 3};
    memcpy(p + n, frame, sizeof frame);
    return check("a.jpg", p, n + sizeof frame);
}

static int gif(int w, int h) {
    uint8_t p[13] = {'G', 'I', 'F', '8', '9', 'a', w, w >> 8, h, h >> 8};
    return check("a.gif", p, sizeof p);
}

static void picture_checks(void) {
    EQ(png(2000, 2000, 8, 0), VM_PIC_OK);
    EQ(png(2001, 2000, 8, 0), VM_PIC_TOO_BIG);
    EQ(png(2000, 1000, 8, 1), VM_PIC_OK);
    EQ(png(2000, 1001, 8, 1), VM_PIC_TOO_BIG);
    EQ(png(10, 10, 16, 0), VM_PIC_BAD);
    EQ(png(0, 10, 8, 0), VM_PIC_BAD);
    EQ(jpeg(0xc0, 2000, 2000, 100), VM_PIC_OK);
    EQ(jpeg(0xc0, 4096, 4096, 100), VM_PIC_TOO_BIG);
    EQ(jpeg(0xc2, 1600, 1200, 60000), VM_PIC_OK);
    EQ(jpeg(0xc2, 2000, 1500, 60000), VM_PIC_TOO_BIG);
    EQ(jpeg(0xc0, 2000, 1500, 60000), VM_PIC_OK);
    EQ(jpeg(0xc3, 100, 100, 10), VM_PIC_BAD); /* lossless */
    EQ(check("cut.jpg", "\xff\xd8\xff\xe0\x40\x00", 6), VM_PIC_BAD);
    EQ(gif(1000, 2000), VM_PIC_OK);
    EQ(gif(2000, 1500), VM_PIC_TOO_BIG);

    uint8_t bmp[54] = {'B', 'M'};
    bmp[14] = 40; bmp[18] = 100;
    memset(bmp + 22, 0xff, 4); bmp[22] = 0x9c; /* height -100: top down */
    EQ(check("a.bmp", bmp, sizeof bmp), VM_PIC_OK);
    uint8_t tga[18] = {0, 0, 2};
    tga[12] = 100; tga[14] = 50; tga[16] = 24;
    EQ(check("a.tga", tga, sizeof tga), VM_PIC_OK);
    EQ(check("a.jpg", tga, sizeof tga), VM_PIC_BAD); /* TGA only by name */

    static const char hdr[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 9 +X 9\n";
    EQ(check("a.jpg", hdr, sizeof hdr), VM_PIC_BAD);
    EQ(check("a.tga", hdr, sizeof hdr), VM_PIC_BAD);
    EQ(check("a.png", "P6\n9 9\n255\n..................", 29), VM_PIC_BAD);
    EQ(check("a.tga", "8BPS\0\1\0\0\0\0\0\0\0\3\0\0\0\11\0\0\0\11", 22),
       VM_PIC_BAD);

    char path[VM_PATH];
    int w, h;
    put("big.png", "x", 1);
    snprintf(path, sizeof path, "%s/big.png", card);
    EQ(truncate(path, VM_MAX_BYTES + 1), 0);
    EQ(vm_picture_check(path, &w, &h), VM_PIC_TOO_BIG);
    snprintf(path, sizeof path, "%s/gone.png", card);
    EQ(vm_picture_check(path, &w, &h), VM_PIC_LATER);

    EQ(vm_error_is_permanent("outofmem"), 0);
    EQ(vm_error_is_permanent("can't fopen"), 0);
    EQ(vm_error_is_permanent("bad png sig"), 1);
}

static void remove_tree(const char *path) {
    DIR *d = opendir(path);
    struct dirent *e;
    while (d && (e = readdir(d)) != NULL) {
        char inner[1024];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(inner, sizeof inner, "%s/%s", path, e->d_name);
        remove_tree(inner);
    }
    if (d) closedir(d);
    remove(path);
}

int main(void) {
    /* extensions */
    EQ(vm_wanted(VM_MUSIC, "a.MP3"), 1);
    EQ(vm_wanted(VM_MUSIC, "a.mp4"), 0);
    EQ(vm_wanted(VM_VIDEO, "a.webm"), 1);
    EQ(vm_wanted(VM_GALLERY, "a.jpeg"), 1);
    EQ(vm_wanted(VM_GALLERY, "a.txt"), 0);
    EQ(vm_wanted(VM_BOOKS, "a.EPUB"), 1);
    EQ(vm_wanted(VM_BOOKS, "a.pdf"), 1);
    EQ(vm_wanted(VM_BOOKS, "a.mp3"), 0);
    EQ(vm_wanted(VM_MUSIC, ".hidden.mp3"), 0);
    EQ(vm_wanted(VM_MUSIC, "noext"), 0);

    /* subtitles */
    char t[64];
    vm_subtitle(VM_MUSIC, "/x/a.b.mp3", 0, t, sizeof t); STR(t, "MP3 audio");
    vm_subtitle(VM_VIDEO, "a.mp4", 0, t, sizeof t); STR(t, "MP4 video");
    vm_subtitle(VM_GALLERY, "a.jpg", 0, t, sizeof t); STR(t, "JPG picture");
    vm_subtitle(VM_BOOKS, "a.epub", 0, t, sizeof t); STR(t, "EPUB book");
    vm_subtitle(VM_BOOKS, "Old.Books", 1, t, sizeof t); STR(t, "Folder");
    vm_extension("/a.dir/plain", t, sizeof t); STR(t, "");

    /* merge */
    snprintf(card, sizeof card, "/tmp/vm_test_XXXXXX");
    if (!mkdtemp(card)) {
        puts("FAIL: no temporary folder");
        return 1;
    }
    make("roms", 1);
    make("roms/music", 1);
    make("Music", 1);
    make("Music/album", 1);
    make("roms/music/charlie.mp3", 0);
    make("Music/alpha.ogg", 0);
    make("Music/Bravo.wav", 0);
    make("Music/.secret.mp3", 0);
    make("Music/cover.jpg", 0);
    make("Music/album/one.mp3", 0);

    char roms[96];
    snprintf(roms, sizeof roms, "%s/roms", card);
    VmList list = {0};
    vm_scan(&list, VM_MUSIC, roms, card, ""); /* roms/audio is not there */
    EQ(list.count, 4);
    STR(below(&list, 0), "Music/album");
    EQ(list.items[0].is_dir, 1);
    STR(below(&list, 1), "Music/alpha.ogg");
    STR(below(&list, 2), "Music/Bravo.wav");
    STR(below(&list, 3), "roms/music/charlie.mp3");
    EQ(vm_find(&list, list.items[2].path), 2);
    EQ(vm_find(&list, "/nowhere"), -1);

    char folder[VM_PATH], up[VM_PATH];
    snprintf(folder, sizeof folder, "%s/Music/album", card);
    vm_scan(&list, VM_MUSIC, roms, card, folder);
    EQ(list.count, 1);
    STR(below(&list, 0), "Music/album/one.mp3");
    EQ(vm_inside(VM_MUSIC, roms, card, folder), 1);
    EQ(vm_inside(VM_VIDEO, roms, card, folder), 0);
    vm_parent(VM_MUSIC, roms, card, folder, up, sizeof up); STR(up, "");
    char deeper[VM_PATH + 8];
    snprintf(deeper, sizeof deeper, "%s/cd2", folder);
    vm_parent(VM_MUSIC, roms, card, deeper, up, sizeof up); STR(up, folder);
    snprintf(deeper, sizeof deeper, "%s/../x", folder);
    EQ(vm_inside(VM_MUSIC, roms, card, deeper), 0);

    vm_scan(&list, VM_BOOKS, roms, card, "");
    EQ(list.count, 0);
    vm_free(&list);

    /* roms sources follow the roms path, the others stay on the card */
    make("usb", 1);
    make("usb/music", 1);
    make("usb/music/delta.mp3", 0);
    char otg[96];
    snprintf(otg, sizeof otg, "%s/usb", card);
    vm_scan(&list, VM_MUSIC, otg, card, "");
    EQ(list.count, 4);
    STR(below(&list, 3), "usb/music/delta.mp3");
    snprintf(folder, sizeof folder, "%s/music/x", otg);
    EQ(vm_inside(VM_MUSIC, otg, card, folder), 1);
    EQ(vm_inside(VM_MUSIC, roms, card, folder), 0);

    /* a path too long to hold is left out */
    char a[201], b[201], name[151], rel[600];
    memset(a, 'a', 200); a[200] = 0;
    memset(b, 'b', 200); b[200] = 0;
    memset(name, 'c', 146); strcpy(name + 146, ".mp3");
    snprintf(rel, sizeof rel, "Music/%s", a); make(rel, 1);
    snprintf(rel, sizeof rel, "Music/%s/%s", a, b); make(rel, 1);
    snprintf(rel, sizeof rel, "Music/%s/%s/ok.mp3", a, b); make(rel, 0);
    snprintf(rel, sizeof rel, "Music/%s/%s/%s", a, b, name); make(rel, 0);
    snprintf(folder, sizeof folder, "%s/Music/%s/%s", card, a, b);
    vm_scan(&list, VM_MUSIC, roms, card, folder);
    EQ(list.count, 1);
    vm_free(&list);

    /* failed pictures, and the list going round */
    static VmFailed failed;
    EQ(vm_has_failed(&failed, "/a"), 0);
    vm_add_failed(&failed, "/a", VM_PIC_TOO_BIG);
    vm_add_failed(&failed, "/a", VM_PIC_BAD);
    EQ(vm_has_failed(&failed, "/a"), VM_PIC_TOO_BIG);
    EQ(failed.next, 1);
    for (int i = 0; i < VM_FAILED; i++) {
        char p[16];
        snprintf(p, sizeof p, "/n%d", i);
        vm_add_failed(&failed, p, VM_PIC_BAD);
    }
    EQ(failed.next, 1);
    EQ(vm_has_failed(&failed, "/a"), 0); /* the oldest has made room */
    EQ(vm_has_failed(&failed, "/n0"), VM_PIC_BAD);
    EQ(vm_has_failed(&failed, "/n127"), VM_PIC_BAD);

    /* thumbnails: the one unused the longest goes */
    static VmThumbs thumbs;
    char p[16];
    EQ(vm_thumb_get(&thumbs, "/t0") == NULL, 1);
    for (int i = 0; i < VM_THUMBS; i++) {
        snprintf(p, sizeof p, "/t%d", i);
        vm_thumb_put(&thumbs, p)[0] = (uint16_t)(i + 1);
    }
    EQ(vm_thumb_get(&thumbs, "/t0")[0], 1); /* touched: /t1 is now oldest */
    vm_thumb_put(&thumbs, "/new");
    EQ(vm_thumb_get(&thumbs, "/t0") != NULL, 1);
    EQ(vm_thumb_get(&thumbs, "/t1") == NULL, 1);
    EQ(vm_thumb_get(&thumbs, "/t39")[0], 40);

    picture_checks();

    /* which reader */
    EQ(vm_book_reader("/c/roms", "/c/roms/epub/books/a.epub", 1, 1), VM_BOOK_FROGGY);
    EQ(vm_book_reader("/c/roms", "/c/roms/epub/books/a.EPUB", 1, 1), VM_BOOK_FROGGY);
    EQ(vm_book_reader("/c/roms", "/c/roms/epub/books/a.pdf", 1, 1), VM_BOOK_EBOOK);
    EQ(vm_book_reader("/c/roms", "/c/roms/Ebook/a.epub", 1, 1), VM_BOOK_EBOOK);
    EQ(vm_book_reader("/c/roms", "/c/Ebook/a.mobi", 1, 1), VM_BOOK_EBOOK);
    EQ(vm_book_reader("/c/roms", "/c/roms/epub/books/a.epub", 1, 0), VM_BOOK_EBOOK);
    EQ(vm_book_reader("/c/roms", "/c/Ebook/a.epub", 0, 1), VM_BOOK_FROGGY);
    EQ(vm_book_reader("/c/roms", "/c/Ebook/a.pdf", 0, 1), VM_BOOK_NONE);
    EQ(vm_book_reader("/c/roms", "/c/Ebook/a.epub", 0, 0), VM_BOOK_NONE);

    /* the place file */
    char place[96], got_folder[VM_PATH], got_focus[VM_PATH];
    int tab = -1;
    snprintf(place, sizeof place, "%s/place", card);
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 0); /* not there */
    EQ(vm_place_save(place, 2, "", "/x/a b.jpg"), 1);
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 1);
    EQ(tab, 2); STR(got_folder, ""); STR(got_focus, "/x/a b.jpg");
    put("place", "3\n/f\n", 5);             /* a line missing */
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 0);
    put("place", "3\n/f\n/cut", 9);         /* cut short */
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 0);
    put("place", "x\n\n\n", 4);              /* no tab number */
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 0);
    char long_line[700];
    memset(long_line, 'z', sizeof long_line);
    memcpy(long_line, "1\n", 2);
    memcpy(long_line + 697, "\n\n", 3);
    put("place", long_line, 699);
    EQ(vm_place_load(place, &tab, got_folder, got_focus), 0);

    /* crop and fit */
    int x, y, w, h;
    vm_crop(100, 100, 72, 40, &x, &y, &w, &h);
    EQ(x, 0); EQ(w, 100); EQ(h, 55); EQ(y, 22);
    vm_crop(4000, 100, 72, 40, &x, &y, &w, &h);
    EQ(w, 180); EQ(h, 100); EQ(x, 1910);
    vm_fit(100, 200, 278, 168, &w, &h); EQ(w, 84); EQ(h, 168);
    vm_fit(556, 100, 278, 168, &w, &h); EQ(w, 278); EQ(h, 50);
    vm_fit(4096, 1, 278, 168, &w, &h); EQ(h, 1);

    /* scaling: 2x2 red, red, blue, blue averaged to one pixel */
    static const uint8_t rgb[12] = {255, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 255};
    uint16_t out[4] = {0};
    vm_scale(rgb, 3, 2, 0, 0, 2, 2, out, 2, 1, 1, 0);
    EQ(out[0], (127 >> 3 << 11) | (127 >> 3));
    vm_scale(rgb, 3, 2, 0, 1, 2, 1, out, 2, 2, 2, 0); /* up, bottom row only */
    EQ(out[0], 0x001f); EQ(out[3], 0x001f);
    static const uint8_t clear[4] = {255, 255, 255, 0};
    vm_scale(clear, 4, 1, 0, 0, 1, 1, out, 1, 1, 1, 0xff0000);
    EQ(out[0], 0xf800);

    remove_tree(card);
    EQ(access(card, F_OK), -1);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
