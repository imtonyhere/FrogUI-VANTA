/* VANTA looks: the eight themes and their live-drawn colours. Pure logic with
 * no FrogUI globals, so it can be unit-tested off the device. */
#ifndef VANTA_LOOK_H
#define VANTA_LOOK_H

#include <stdint.h>

/* A look is one colour of one theme. Look 0 is midnight (Glass), the fallback. */
#define VANTA_THEMES 8
#define VANTA_LOOKS 29

/* All 0xRRGGBB. The first six come from look.json; the rest follow from them. */
typedef struct {
    uint32_t text, text2, muted, accent, warning, danger;
    uint32_t panel, border;     /* dialog and toast */
    uint32_t track;             /* progress bars and sliders */
    uint32_t line;              /* dividers, pills and slider knob */
    uint32_t empty;             /* an unfilled code dot */
    uint32_t letterbox, slot;   /* Media Hub picture backgrounds */
    uint32_t charge;            /* battery while charging */
} VantaLook;

const char *vanta_look_key(int look);  /* "midnight": folder and setting */
const char *vanta_look_name(int look); /* the colour, shown in Settings */
int vanta_look_theme(int look);        /* 0 .. VANTA_THEMES - 1 */
const char *vanta_theme_name(int theme); /* "Glass" */
/* The next look, dir +1 or -1, among those has() accepts. Theme: the next
 * theme with any, at its default (first) colour if that one is there. Colour:
 * within the look's theme. Nothing else to go to: look itself. */
typedef int (*VantaHas)(int look, void *context);
int vanta_look_next_theme(int look, int dir, VantaHas has, void *context);
int vanta_look_next_colour(int look, int dir, VantaHas has, void *context);
int vanta_look_index(const char *key); /* unknown: 0 */
void vanta_look_defaults(VantaLook *look); /* midnight */
/* The "#rrggbb" colours in a look.json. A missing or bad one keeps the
 * midnight colour. Returns how many were read. */
int vanta_look_parse(const char *json, VantaLook *look);
int vanta_look_load(const char *path, VantaLook *look); /* 0 if unreadable */

#endif
