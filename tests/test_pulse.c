/* PULSE pure logic: run on the PC or under qemu. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../pulse_draw.h"

static uint16_t rgb565(int r, int g, int b) {
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

static void fill(uint16_t *px, int n, uint16_t c) {
    for (int i = 0; i < n; i++) px[i] = c;
}

int main(void) {
    static uint16_t px[100 * 100], out[PULSE_W * PULSE_H];

    /* accent: a red cover gives a light red; grey gives the fallback */
    fill(px, 100 * 100, rgb565(200, 30, 30));
    uint32_t a = pulse_accent(px, 100, 100, PULSE_FALLBACK);
    assert((a >> 16) > ((a >> 8) & 255) && (a >> 16) > (a & 255));
    assert((a >> 16) > 200); /* light enough for dark text on it */
    fill(px, 100 * 100, rgb565(128, 128, 128));
    assert(pulse_accent(px, 100, 100, PULSE_FALLBACK) == PULSE_FALLBACK);
    assert(pulse_accent(NULL, 0, 0, 0x123456) == 0x123456);
    /* a small blue patch on grey still wins */
    for (int y = 40; y < 60; y++)
        for (int x = 40; x < 60; x++) px[y * 100 + x] = rgb565(30, 80, 220);
    a = pulse_accent(px, 100, 100, PULSE_FALLBACK);
    assert((a & 255) > (a >> 16));

    /* backdrop: darker at the bottom than the middle, every pixel written */
    fill(px, 100 * 100, rgb565(240, 240, 240));
    fill(out, PULSE_W * PULSE_H, 0xF81F);
    pulse_backdrop(px, 100, 100, 0xff8040, out);
    int magenta = 0;
    for (int i = 0; i < PULSE_W * PULSE_H; i++) magenta += out[i] == 0xF81F;
    assert(!magenta);
    uint16_t mid = out[240 * PULSE_W + 320], bottom = out[470 * PULSE_W + 320];
    assert((mid >> 11) > (bottom >> 11));
    /* plain and odd shapes do not crash */
    pulse_backdrop(NULL, 0, 0, 0x8fc8ff, out);
    pulse_backdrop(px, 1, 100, 0x8fc8ff, out);
    pulse_backdrop(px, 100, 1, 0x8fc8ff, out);

    /* hexagon */
    assert(pulse_hex_depth(0, 0, 40) > 30);
    assert(pulse_hex_depth(0, 39, 40) > 0 && pulse_hex_depth(0, 41, 40) < 0);
    assert(pulse_hex_depth(34, 0, 40) > 0 && pulse_hex_depth(35, 0, 40) < 0);

    /* ribbon */
    int x, y, s;
    assert(pulse_ribbon_slot(0, &x, &y, &s) && s == 196 && x == 222 && y == 92);
    assert(pulse_ribbon_slot(-1, &x, &y, &s) && s == 128 && y == 126);
    assert(pulse_ribbon_slot(2, &x, &y, &s) && s == 92);
    assert(!pulse_ribbon_slot(3, &x, &y, &s) && !pulse_ribbon_slot(-3, &x, &y, &s));

    /* home focus */
    PulseFocus f = {0, 0, PULSE_TAB_MEDIA};
    assert(!pulse_home_move(&f, PULSE_LEFT, 4));
    assert(pulse_home_move(&f, PULSE_RIGHT, 4) && f.item == 1);
    f.item = 3;
    assert(!pulse_home_move(&f, PULSE_RIGHT, 4));
    assert(pulse_home_move(&f, PULSE_UP, 4) && f.row == PULSE_ROW_BAR && f.item == 3);
    assert(!pulse_home_move(&f, PULSE_UP, 4));
    assert(pulse_home_move(&f, PULSE_RIGHT, 4) && f.tab == PULSE_TAB_BADGES);
    f.tab = PULSE_TAB_POWER;
    assert(!pulse_home_move(&f, PULSE_RIGHT, 4));
    f.tab = PULSE_TAB_PLAY;
    assert(!pulse_home_move(&f, PULSE_LEFT, 4));
    assert(pulse_home_move(&f, PULSE_DOWN, 4) && f.row == PULSE_ROW_RIBBON);
    f.item = 7; /* fewer games now */
    pulse_home_clamp(&f, 2);
    assert(f.item == 1);
    f.item = -3; f.row = 9; f.tab = 99;
    pulse_home_clamp(&f, 0);
    assert(f.item == 0 && f.row == PULSE_ROW_RIBBON && f.tab == PULSE_TAB_MEDIA);

    /* honeycomb: 6, 6, 3 */
    int cx, cy, cx2, cy2;
    pulse_hex_centre(0, &cx, &cy);
    pulse_hex_centre(6, &cx2, &cy2);
    assert(cx2 == cx + 44 && cy2 == cy + 80);
    for (int b = 0; b < 15; b++) {
        pulse_hex_centre(b, &cx, &cy);
        assert(cx - 46 >= 0 && cx + 46 <= PULSE_W && cy + 46 < 386);
    }
    assert(pulse_badge_move(0, PULSE_LEFT, 15) == 0);
    assert(pulse_badge_move(0, PULSE_RIGHT, 15) == 1);
    assert(pulse_badge_move(5, PULSE_RIGHT, 15) == 5);
    assert(pulse_badge_move(0, PULSE_UP, 15) == 0);
    assert(pulse_badge_move(2, PULSE_DOWN, 15) == 8);
    assert(pulse_badge_move(11, PULSE_DOWN, 15) == 14); /* short last row */
    assert(pulse_badge_move(14, PULSE_RIGHT, 15) == 14);
    assert(pulse_badge_move(14, PULSE_DOWN, 15) == 14);
    assert(pulse_badge_move(13, PULSE_UP, 15) == 7);
    assert(pulse_badge_move(99, PULSE_UP, 15) == 0);

    char t[] = "Celeste Classic 2!";
    pulse_upper(t);
    assert(!strcmp(t, "CELESTE CLASSIC 2!"));

    puts("pulse: all passed");
    return 0;
}
