/* PULSE: the cover-first theme. The pure parts (colour from a cover, the
 * blurred backdrop, layout and focus) with no FrogUI globals, so they can be
 * unit-tested off the device. */
#ifndef PULSE_DRAW_H
#define PULSE_DRAW_H

#include <stdint.h>

#define PULSE_W 640
#define PULSE_H 480
#define PULSE_FALLBACK 0x8fc8ffu /* the accent when a cover has no colour */

/* The cover's liveliest colour, made light enough for a button: 0xRRGGBB.
 * px is RGB565, w x h. No clear colour (grey, black): fallback. */
uint32_t pulse_accent(const uint16_t *px, int w, int h, uint32_t fallback);

/* The 640x480 RGB565 background for a cover: a blurred, tinted, darkened
 * stretch of it. src NULL: a plain dark backdrop in the accent's colour. */
void pulse_backdrop(const uint16_t *src, int w, int h, uint32_t accent,
                    uint16_t *out);

/* Inside a pointy-top hexagon of circumradius r centred on 0,0: how far in,
 * in pixels from the edge (negative outside). */
float pulse_hex_depth(float x, float y, float r);

/* The Home ribbon: where the cover off places from the centre sits (off
 * -2..2), and its size. 0 for an off outside the ribbon. */
int pulse_ribbon_slot(int off, int *x, int *y, int *size);

/* The Home focus: the ribbon of games (and "All games" last) or the top bar. */
enum { PULSE_ROW_RIBBON, PULSE_ROW_BAR };
enum { PULSE_TAB_PLAY, PULSE_TAB_MEDIA, PULSE_TAB_BADGES, PULSE_TAB_SETTINGS,
       PULSE_TAB_POWER, PULSE_TABS };
enum { PULSE_LEFT, PULSE_RIGHT, PULSE_UP, PULSE_DOWN };
typedef struct {
    int row;  /* PULSE_ROW_* */
    int item; /* 0..items-1 on the ribbon */
    int tab;  /* PULSE_TAB_* on the bar */
} PulseFocus;
/* Keep the focus valid for this many ribbon items (at least 1). */
void pulse_home_clamp(PulseFocus *focus, int items);
/* One d-pad step; rows stop at their ends. Returns 1 if the focus moved. */
int pulse_home_move(PulseFocus *focus, int key, int items);

/* The Badges honeycomb: rows of 6, 6 and 3. */
#define PULSE_HEX_COLS 6
void pulse_hex_centre(int badge, int *cx, int *cy);
/* One d-pad step among count badges; stops at the edges. */
int pulse_badge_move(int badge, int key, int count);

/* Upper-case ASCII letters, in place. */
void pulse_upper(char *text);

#endif
