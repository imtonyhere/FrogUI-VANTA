/* Unit test for vanta_home.c (cross-compile with -EL -static, run under
 * qemu-mipsel; or any host compiler). */
#include "../vanta_home.h"

#include <stdio.h>
#include <string.h>

static int checks, failures;
#define EQ(a, b) do { long x_ = (long)(a), y_ = (long)(b); checks++; \
    if (x_ != y_) { failures++; \
        printf("FAIL line %d: %s = %ld, wanted %ld\n", __LINE__, #a, x_, y_); } \
} while (0)
#define STR(a, b) do { checks++; if (strcmp((a), (b))) { failures++; \
    printf("FAIL line %d: \"%s\", wanted \"%s\"\n", __LINE__, (a), (b)); } } while (0)

/* 10 px for every character (UTF-8 continuation bytes are free) */
static int measure(const char *s, void *context) {
    int n = 0;
    (void)context;
    for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
    return n * 10;
}

int main(void) {
    VantaFocus f = {0, 0, 0};

    /* cards stop at both ends */
    EQ(vanta_home_move(&f, VH_LEFT, 3), 0);
    for (int i = 1; i < 4; i++) { EQ(vanta_home_move(&f, VH_RIGHT, 3), 1); EQ(f.card, i); }
    EQ(vanta_home_move(&f, VH_RIGHT, 3), 0);
    EQ(vanta_home_move(&f, VH_DOWN, 3), 0);

    /* up: first tile; 3 games + All; down: back to the same card */
    f.card = 2;
    f.tile = 3;
    EQ(vanta_home_move(&f, VH_UP, 3), 1);
    EQ(f.row, 1); EQ(f.tile, 0); EQ(f.card, 2);
    EQ(vanta_home_move(&f, VH_UP, 3), 1);   /* on to the power button */
    EQ(f.row, VH_ROW_POWER);
    EQ(vanta_home_move(&f, VH_UP, 3), 0);
    EQ(vanta_home_move(&f, VH_LEFT, 3), 0);
    EQ(vanta_home_move(&f, VH_RIGHT, 3), 0);
    EQ(vanta_home_move(&f, VH_DOWN, 3), 1);
    EQ(f.row, VH_ROW_RECENT); EQ(f.tile, 0); EQ(f.card, 2);
    for (int i = 0; i < 5; i++) vanta_home_move(&f, VH_RIGHT, 3);
    EQ(f.tile, 3);
    EQ(vanta_home_move(&f, VH_DOWN, 3), 1);
    EQ(f.row, 0); EQ(f.card, 2);

    /* no recent games: straight to the power button and back */
    EQ(vanta_home_move(&f, VH_UP, 0), 1);
    EQ(f.row, VH_ROW_POWER);
    EQ(vanta_home_move(&f, VH_DOWN, 0), 1);
    EQ(f.row, VH_ROW_CARDS); EQ(f.card, 2);
    f.row = VH_ROW_POWER;
    vanta_home_clamp(&f, 0);
    EQ(f.row, VH_ROW_POWER);
    f.row = 9;
    vanta_home_clamp(&f, 3);
    EQ(f.row, VH_ROW_CARDS);
    /* one game: game, All */
    vanta_home_move(&f, VH_UP, 1);
    vanta_home_move(&f, VH_RIGHT, 1);
    vanta_home_move(&f, VH_RIGHT, 1);
    EQ(f.tile, 1);

    /* stored focus that no longer fits */
    f = (VantaFocus){1, 9, 7};
    vanta_home_clamp(&f, 1);
    EQ(f.card, 0); EQ(f.tile, 1); EQ(f.row, 1);
    vanta_home_clamp(&f, 0);
    EQ(f.row, 0); EQ(f.tile, 0);
    f = (VantaFocus){1, -1, -4};
    vanta_home_clamp(&f, 3);
    EQ(f.row, 1); EQ(f.card, 0); EQ(f.tile, 0);

    /* wrapping: upper case, greedy, at most 3 lines, long words cut */
    char l[VH_NAME_LINES][VH_LINE_CAP];
    EQ(vanta_wrap("Tobu Tobu Girl", l, 50, measure, 0), 3);
    STR(l[0], "TOBU"); STR(l[1], "TOBU"); STR(l[2], "GIRL");
    EQ(vanta_wrap("go to the x", l, 60, measure, 0), 2);
    STR(l[0], "GO TO"); STR(l[1], "THE X");
    EQ(vanta_wrap("Streemerz", l, 50, measure, 0), 1);
    STR(l[0], "STREE");
    EQ(vanta_wrap("a_b  c", l, 100, measure, 0), 1);
    STR(l[0], "A B C");
    EQ(vanta_wrap("one two three four five", l, 50, measure, 0), 3);
    EQ(vanta_wrap("", l, 50, measure, 0), 0);
    EQ(vanta_wrap("   ", l, 50, measure, 0), 0);
    EQ(vanta_wrap("ab\xc3\xa9\xc3\xa9", l, 30, measure, 0), 1);
    STR(l[0], "AB\xc3\xa9");
    EQ(vanta_wrap("wide", l, 0, measure, 0), 1);
    STR(l[0], "W");
    {
        char big[1000];
        memset(big, 'a', sizeof big - 1);
        big[sizeof big - 1] = '\0';
        EQ(vanta_wrap(big, l, 100000, measure, 0), 1);
        EQ(strlen(l[0]), VH_LINE_CAP - 1);
    }
    EQ(vanta_widest_word("Lan Master", measure, 0), 60);

    /* which Recents entries are games */
    {
        static const char *const apps[] = {"/mnt/sdcard/cubegm/ebook",
            "/mnt/sdcard/cubegm/cores/froggyreader_libretro.so", 0};
        const char *gb = "/mnt/sdcard/cubegm/cores/gambatte_libretro.so";
        EQ(vanta_is_game(gb, "/mnt/sdcard/roms/gb/a.gb", 0, apps), 1);
        EQ(vanta_is_game(gb, "", 0, apps), 0);
        EQ(vanta_is_game(gb, "/mnt/sdcard/cubegm/cores/x.so", 0, apps), 0);
        EQ(vanta_is_game(gb, "/mnt/sdcard/roms/music/a.mp3", 1, apps), 0);
        EQ(vanta_is_game(apps[0], "/mnt/sdcard/roms/gb/book.pdf", 0, apps), 0);
        EQ(vanta_is_game(apps[1], "/mnt/sdcard/roms/gb/b.epub", 0, apps), 0);
    }

    /* colour: stable and in range */
    EQ(vanta_name_colour("Anguna", 9), vanta_name_colour("Anguna", 9));
    EQ(vanta_name_colour("Anguna", 9) < 9, 1);
    EQ(vanta_name_colour("x", 0), 0);
    {
        int seen = 0;
        const char *names[] = {"Anguna", "Dangan", "Tuff", "Xump 2", "Apotris"};
        for (int i = 0; i < 5; i++) seen |= 1 << vanta_name_colour(names[i], 9);
        EQ((seen & (seen - 1)) != 0, 1); /* not all one colour */
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
