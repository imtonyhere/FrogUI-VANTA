/* VANTA Home: the pure logic (focus movement, tile names and colours). No
 * FrogUI globals, so it can be unit-tested off the device. */
#ifndef VANTA_HOME_H
#define VANTA_HOME_H

#include <stddef.h>
#include <stdint.h>

#define VH_CARDS 4
#define VH_RECENTS 3
#define VH_NAME_LINES 3
#define VH_LINE_CAP 64

enum { VH_CARD_LIBRARY, VH_CARD_MYTHOS, VH_CARD_MEDIA, VH_CARD_BADGES };
enum { VH_ROW_CARDS, VH_ROW_RECENT, VH_ROW_POWER };
enum { VH_LEFT, VH_RIGHT, VH_UP, VH_DOWN };

typedef struct {
    int row;        /* VH_ROW_*: the cards, the recent tiles, the power button */
    int card;       /* 0..VH_CARDS-1, remembered while on the recent row */
    int tile;       /* 0..recents; tile == recents is "All" */
} VantaFocus;

/* Keep the focus valid for this many recent games (0..VH_RECENTS). */
void vanta_home_clamp(VantaFocus *focus, int recents);
/* One d-pad step; rows stop at their ends. Up goes cards -> recent tiles ->
 * power button (the tiles are skipped when there are none), Down goes back.
 * Returns 1 if the focus moved. */
int vanta_home_move(VantaFocus *focus, int key, int recents);

/* Text width in pixels, supplied by the caller. */
typedef int (*VantaMeasure)(const char *text, void *context);
/* Upper-case (ASCII) the name and wrap it into at most VH_NAME_LINES lines of
 * max_width; a word wider than a line is cut. Returns the number of lines. */
int vanta_wrap(const char *name, char lines[VH_NAME_LINES][VH_LINE_CAP],
               int max_width, VantaMeasure measure, void *context);
/* Width of the widest single word, upper-cased. */
int vanta_widest_word(const char *name, VantaMeasure measure, void *context);

/* Is a Recents entry a game? app_folder: the game sits in an e-book, picture,
 * music or video folder. app_cores (NULL-ended) are the programs that open
 * those. Real emulator cores live under /cubegm/, so only the game's own path
 * is checked for that. */
int vanta_is_game(const char *core, const char *path, int app_folder,
                  const char *const *app_cores);

/* A stable 0..count-1 choice for a name. */
unsigned vanta_name_colour(const char *name, unsigned count);

#endif
