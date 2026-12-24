/* VANTA Game Library: the pure logic (list and grid focus, scrolling, names,
 * play time). No FrogUI globals, so it can be unit-tested off the device. */
#ifndef VANTA_LIBRARY_H
#define VANTA_LIBRARY_H

#include <stddef.h>
#include "vanta_home.h"

#define VL_COLS 3
#define VL_GRID_ROWS 2
#define VL_LIST_ROWS 9
#define VL_TO_LIST (-1)

/* The first row to show (of `visible`) so that `selected` is on screen. */
int vanta_scroll(int selected, int first, int visible, int total);
/* One step in the list; stops at both ends. */
int vanta_list_move(int index, int total, int key);
/* One step in the 3-column grid. VL_TO_LIST for LEFT in the first column.
 * DOWN onto a shorter last row lands on its last game. */
int vanta_grid_move(int index, int total, int key);

/* "Not played", "<1m", "12m", "1h 23m". */
void vanta_play_time(long seconds, char *out, size_t size);
/* The name shown for a path: the last part, without the file extension
 * (both parts of .p8.png). Folders keep their whole name. */
void vanta_title(const char *path, int is_dir, char *out, size_t size);
/* Copy text, shortened with "..." until it is at most max_width wide. */
void vanta_ellipsis(const char *text, char *out, size_t size, int max_width,
                    VantaMeasure measure, void *context);

/* What Y does to a game. path_index: its place in the favourites (matched by
 * path) or -1; name_taken: another favourite has the same core and name. */
enum { VL_FAV_REMOVE, VL_FAV_ADD, VL_FAV_NAME_TAKEN, VL_FAV_FULL };
int vanta_favourite_action(int path_index, int name_taken, int count, int max);

/* 1 if the browser would not show this file (path below the roms folder). */
int vanta_search_hidden(const char *relative, int have_ports);

/* 1 for a folder that only holds pictures for the games beside it. */
int vanta_art_folder(const char *name);

/* Play time and times played by game, filled once from the logs. */
#define VL_STATS 4096 /* power of two */
typedef struct {
    unsigned long long hash; /* 0: empty */
    long seconds;
    int times;
} VantaStat;
/* The entry for a path in a table of VL_STATS; NULL if absent (and not added,
 * or the table is full). */
VantaStat *vanta_stat(VantaStat *table, const char *path, int add);

#endif
