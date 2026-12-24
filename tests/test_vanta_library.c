/* Unit test for vanta_library.c (cross-compile with -EL -static, run under
 * qemu-mipsel; or any host compiler). */
#include "../vanta_library.h"

#include <stdio.h>
#include <string.h>

static int checks, failures;
#define EQ(a, b) do { long x_ = (long)(a), y_ = (long)(b); checks++; \
    if (x_ != y_) { failures++; \
        printf("FAIL line %d: %s = %ld, wanted %ld\n", __LINE__, #a, x_, y_); } \
} while (0)
#define STR(a, b) do { checks++; if (strcmp((a), (b))) { failures++; \
    printf("FAIL line %d: \"%s\", wanted \"%s\"\n", __LINE__, (a), (b)); } } while (0)

static int measure(const char *s, void *context) {
    int n = 0;
    (void)context;
    for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
    return n * 10;
}

int main(void) {
    /* scrolling: 9 visible of 20 */
    EQ(vanta_scroll(0, 0, 9, 20), 0);
    EQ(vanta_scroll(8, 0, 9, 20), 0);
    EQ(vanta_scroll(9, 0, 9, 20), 1);
    EQ(vanta_scroll(19, 0, 9, 20), 11);
    EQ(vanta_scroll(5, 11, 9, 20), 5);
    EQ(vanta_scroll(2, 7, 9, 3), 0);   /* list got shorter */
    EQ(vanta_scroll(0, 0, 9, 0), 0);

    /* list */
    EQ(vanta_list_move(0, 3, VH_UP), 0);
    EQ(vanta_list_move(0, 3, VH_DOWN), 1);
    EQ(vanta_list_move(2, 3, VH_DOWN), 2);
    EQ(vanta_list_move(0, 0, VH_DOWN), 0);

    /* grid of 8: rows 0-2, 3-5, 6-7 */
    EQ(vanta_grid_move(0, 8, VH_LEFT), VL_TO_LIST);
    EQ(vanta_grid_move(3, 8, VH_LEFT), VL_TO_LIST);
    EQ(vanta_grid_move(4, 8, VH_LEFT), 3);
    EQ(vanta_grid_move(1, 8, VH_RIGHT), 2);
    EQ(vanta_grid_move(2, 8, VH_RIGHT), 2);
    EQ(vanta_grid_move(7, 8, VH_RIGHT), 7);
    EQ(vanta_grid_move(1, 8, VH_UP), 1);
    EQ(vanta_grid_move(4, 8, VH_UP), 1);
    EQ(vanta_grid_move(1, 8, VH_DOWN), 4);
    EQ(vanta_grid_move(5, 8, VH_DOWN), 7); /* short last row */
    EQ(vanta_grid_move(6, 8, VH_DOWN), 6);
    EQ(vanta_grid_move(0, 0, VH_RIGHT), VL_TO_LIST);
    /* rows on screen */
    EQ(vanta_scroll(7 / VL_COLS, 0, VL_GRID_ROWS, 3), 1);

    char t[64];
    vanta_play_time(0, t, sizeof t); STR(t, "Not played");
    vanta_play_time(-5, t, sizeof t); STR(t, "Not played");
    vanta_play_time(59, t, sizeof t); STR(t, "<1m");
    vanta_play_time(720, t, sizeof t); STR(t, "12m");
    vanta_play_time(4980, t, sizeof t); STR(t, "1h 23m");
    vanta_play_time(3600, t, sizeof t); STR(t, "1h 0m");

    vanta_title("/r/gb/Tobu Tobu Girl.gb", 0, t, sizeof t); STR(t, "Tobu Tobu Girl");
    vanta_title("/r/pico8/Celeste Classic.p8.png", 0, t, sizeof t); STR(t, "Celeste Classic");
    vanta_title("/r/pico8/carnival_0.2.2.p8", 0, t, sizeof t); STR(t, "carnival_0.2.2");
    vanta_title("/r/scummvm/Game v1.5", 1, t, sizeof t); STR(t, "Game v1.5");
    vanta_title("/r/gb/.hidden", 0, t, sizeof t); STR(t, ".hidden");
    vanta_title("plain", 0, t, sizeof t); STR(t, "plain");

    vanta_ellipsis("Short", t, sizeof t, 80, measure, 0); STR(t, "Short");
    vanta_ellipsis("Blade Buster", t, sizeof t, 80, measure, 0); STR(t, "Blade...");
    vanta_ellipsis("ab\xc3\xa9\xc3\xa9""cdef", t, sizeof t, 60, measure, 0); STR(t, "ab\xc3\xa9...");
    vanta_ellipsis("anything", t, sizeof t, 0, measure, 0); STR(t, "...");
    {
        char small[8];
        vanta_ellipsis("abcdefghij", small, sizeof small, 1000, measure, 0);
        STR(small, "abcd...");
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
