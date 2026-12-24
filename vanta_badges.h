/* VANTA Badges: counting rules. Pure C with no FrogUI globals, so it can be
 * unit-tested off the device. All file paths are passed in. */
#ifndef VANTA_BADGES_H
#define VANTA_BADGES_H

#define VB_COUNT 9
#define VB_LEVELS 10
#define VB_MIN_SECONDS 30

enum {
    VB_COLLECTOR, VB_MARATHON, VB_REGULAR, VB_EXPLORER, VB_HAT_TRICK,
    VB_CURATOR, VB_COMEBACK, VB_QUICK_DRAW, VB_CHAMPION
};

typedef struct {
    long value[VB_COUNT]; /* games, hours, visits, ... */
    int level[VB_COUNT];  /* 0..VB_LEVELS */
} VantaBadges;

const char *vanta_name(int badge);
const char *vanta_counts(int badge); /* what the badge counts */
const char *vanta_unit(int badge);
int vanta_goal(int badge, int index); /* index 0..VB_LEVELS-1 */
int vanta_level_for(int badge, long value);

/* Count from the logs. Missing files count as empty. level[] is computed only
 * from these logs (saved levels are not applied). */
void vanta_compute(const char *sessions_path, const char *visits_path,
                   int favourites, VantaBadges *out);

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
unsigned vanta_update(const char *sessions_path, const char *visits_path,
                      const char *saved_path, int favourites, VantaBadges *out);

#endif
