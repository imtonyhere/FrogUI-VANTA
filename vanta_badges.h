/* VANTA Badges: counting rules. Pure C with no FrogUI globals, so it can be
 * unit-tested off the device. All file paths are passed in. */
#ifndef VANTA_BADGES_H
#define VANTA_BADGES_H

#define VB_COUNT 15
#define VB_LEVELS 10
#define VB_MIN_SECONDS 30

enum {
    VB_COLLECTOR, VB_MARATHON, VB_REGULAR, VB_EXPLORER, VB_HAT_TRICK,
    VB_CURATOR, VB_COMEBACK, VB_QUICK_DRAW, VB_CHAMPION,
    VB_COMPLETIONIST, VB_HOPPER, VB_BOOKWORM, VB_MOVIE, VB_PHOTO, VB_HUNTER
};

/* What is counted from. A NULL or missing file or folder counts as empty. */
typedef struct {
    const char *sessions;    /* play_sessions.txt */
    const char *visits;      /* vanta_visits.txt */
    const char *media;       /* vanta_media_log.txt: "book|video<TAB>/path" */
    const char *screenshots; /* folder of .bmp and .png files */
    const char *marker;      /* written by vanta_reset: counting starts there */
    int favourites;
    int total_games;         /* games on the card; 0: not counted */
} VantaSources;

typedef struct {
    long value[VB_COUNT]; /* games, hours, visits, ... */
    int level[VB_COUNT];  /* 0..VB_LEVELS */
} VantaBadges;

const char *vanta_name(int badge);
const char *vanta_counts(int badge); /* what the badge counts */
const char *vanta_unit(int badge);
int vanta_goal(int badge, int index); /* index 0..VB_LEVELS-1 */
int vanta_level_for(int badge, long value);

/* Count from the sources. level[] is computed only from them (saved levels are
 * not applied). Completionist is the share of total_games that were played and
 * are still on the card; Badge Hunter is the sum of the other levels. */
void vanta_compute(const VantaSources *src, VantaBadges *out);

/* Call for every session that counts (30 s or more), as the badges read them. */
void vanta_each_session(const char *sessions_path,
                        void (*session)(const char *game_path, void *context),
                        void *context);

/* Highest levels ever earned. A missing file gives all zeros. */
void vanta_load_saved(const char *path, int levels[VB_COUNT]);
/* Atomic write (tmp + rename). Returns 0 on success. */
int vanta_save(const char *path, const int levels[VB_COUNT]);

/* Compute, apply max(computed, saved) to out->level, save if anything rose.
 * Returns a bit mask of the badges that gained a level. */
unsigned vanta_update(const VantaSources *src, const char *saved_path,
                      VantaBadges *out);

/* Reset achievements: note in src->marker how far every log has got, so that
 * counting starts again from here, and clear the saved levels. The logs are
 * not touched. Returns 0 on success, -1 if nothing changed, -2 if only the
 * levels were cleared. */
int vanta_reset(const VantaSources *src, const char *saved_path);

#endif
