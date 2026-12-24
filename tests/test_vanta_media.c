/* Unit test for vanta_media.c (cross-compile with -EL -static, run under
 * qemu-mipsel; or any host compiler). Makes its own folders in /tmp. */
#include "../vanta_media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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

    VmList list = {0};
    vm_scan(&list, VM_MUSIC, card, ""); /* roms/audio is not there */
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
    vm_scan(&list, VM_MUSIC, card, folder);
    EQ(list.count, 1);
    STR(below(&list, 0), "Music/album/one.mp3");
    EQ(vm_inside(VM_MUSIC, card, folder), 1);
    EQ(vm_inside(VM_VIDEO, card, folder), 0);
    vm_parent(VM_MUSIC, card, folder, up, sizeof up); STR(up, "");
    char deeper[VM_PATH + 8];
    snprintf(deeper, sizeof deeper, "%s/cd2", folder);
    vm_parent(VM_MUSIC, card, deeper, up, sizeof up); STR(up, folder);
    snprintf(deeper, sizeof deeper, "%s/../x", folder);
    EQ(vm_inside(VM_MUSIC, card, deeper), 0);

    vm_scan(&list, VM_BOOKS, card, "");
    EQ(list.count, 0);
    vm_free(&list);

    /* failed pictures */
    static VmFailed failed;
    EQ(vm_has_failed(&failed, "/a"), 0);
    vm_add_failed(&failed, "/a");
    vm_add_failed(&failed, "/a");
    EQ(vm_has_failed(&failed, "/a"), 1);
    EQ(failed.next, 1);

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

    char command[96];
    snprintf(command, sizeof command, "%s", card);
    printf("%d checks, %d failures (files in %s)\n", checks, failures, command);
    return failures != 0;
}
