/* VANTA Badges: counting rules.
 *
 * Sources: picoarch's play_sessions.txt ("start<TAB>seconds<TAB>path" per
 * line), vanta_visits.txt ("boot<TAB>N" per power-on, N = number of session
 * lines at that moment), the favourites count, the Media Hub's log and the
 * screenshots folder. The console has no real clock, so start times are never
 * used.
 *
 * After a reset the marker file holds how many lines of each log, favourites
 * and screenshots there were; only what came later counts.
 *
 * Damaged lines and non-game paths (console programs, the e-book reader) are
 * ignored for every count.
 *
 * Everything is streamed; memory use is fixed whatever the file sizes. */
#include "vanta_badges.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define LINE_CAP 1536              /* longer lines are skipped */
#define SESSION_MAX_SECONDS 86400L /* longer is a damaged line */
#define PROGRAM_DIR "/mnt/sdcard/cubegm/"
#define GAME_SLOTS 8192            /* hash table, power of two */
#define GAME_CAP 4096              /* distinct games tracked */
#define FOLDER_CAP 64
#define VISIT_CAP 8192

static const char *const names[VB_COUNT] = {
    "Collector", "Marathon", "Regular", "Explorer", "Hat Trick",
    "Curator", "Comeback", "Quick Draw", "Champion",
    "Completionist", "Console Hopper", "Bookworm", "Movie Night",
    "Photographer", "Badge Hunter"
};
static const char *const counts[VB_COUNT] = {
    "Try different games", "Total time played", "Power-ons where you played",
    "Play on different consoles", "Visits with 3+ different games",
    "Games in Favourites", "Went back to a game you played", "Games started",
    "Hours on one single game", "Games on the card you tried",
    "Power-ons with 3+ consoles", "Books opened", "Videos watched",
    "Screenshots taken", "Badge levels earned"
};
static const char *const units[VB_COUNT] = {
    "games", "hours", "visits", "consoles", "visits",
    "favourites", "times", "starts", "hours",
    "percent", "visits", "books", "videos", "shots", "levels"
};
static const int goals[VB_COUNT][VB_LEVELS] = {
    {1, 3, 5, 10, 15, 20, 30, 40, 60, 100},
    {1, 3, 5, 10, 20, 35, 50, 75, 100, 150},
    {1, 3, 5, 10, 20, 30, 50, 75, 100, 150},
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
    {1, 2, 3, 5, 8, 12, 16, 24, 32, 50},
    {1, 2, 3, 5, 8, 10, 15, 20, 25, 30},
    {5, 10, 20, 35, 50, 75, 100, 150, 200, 300},
    {5, 10, 25, 50, 75, 100, 150, 200, 300, 500},
    {1, 2, 3, 5, 8, 10, 15, 20, 30, 50},
    {5, 10, 20, 30, 40, 50, 60, 75, 90, 100},
    {1, 2, 3, 5, 8, 12, 16, 24, 32, 50},
    {1, 3, 5, 10, 15, 25, 40, 60, 80, 100},
    {1, 3, 5, 10, 15, 25, 40, 60, 80, 100},
    {1, 5, 10, 25, 50, 75, 100, 150, 200, 300},
    {5, 10, 20, 30, 45, 60, 80, 100, 120, 140}
};

const char *vanta_name(int b) { return names[b]; }
const char *vanta_counts(int b) { return counts[b]; }
const char *vanta_unit(int b) { return units[b]; }
int vanta_goal(int b, int i) { return goals[b][i]; }

int vanta_level_for(int b, long value) {
    int level = 0;
    while (level < VB_LEVELS && value >= goals[b][level]) level++;
    return level;
}

/* One line, without the line ending. Returns 0 at end of file. *bad is set for
 * over-long lines and lines holding NUL bytes (a torn FAT write). */
static int read_line(FILE *f, char *buf, size_t cap, int *bad) {
    size_t n = 0;
    int c, any = 0;
    *bad = 0;
    while ((c = getc_unlocked(f)) != EOF) {
        any = 1;
        if (c == '\n') break;
        if (c == '\0' || n + 1 >= cap) *bad = 1;
        else buf[n++] = (char)c;
    }
    if (!any) return 0;
    while (n && buf[n - 1] == '\r') n--;
    buf[n] = '\0';
    return 1;
}

/* Non-negative decimal number ending at `stop`; -1 if malformed. */
static long parse_number(const char *s, char stop, const char **end) {
    long v = 0;
    if (*s < '0' || *s > '9') return -1;
    for (; *s >= '0' && *s <= '9'; s++)
        if (v < 100000000L) v = v * 10 + (*s - '0');
    if (*s != stop) return -1;
    if (end) *end = s;
    return v;
}

static uint64_t hash_bytes(const char *s, size_t n, int fold) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (fold && c >= 'A' && c <= 'Z') c += 'a' - 'A';
        h = (h ^ c) * 1099511628211ULL;
    }
    return h ? h : 1; /* 0 marks an empty slot */
}

/* The console folder: the part right after "/roms/", else the parent folder. */
static int console_folder(const char *path, const char **start, size_t *len) {
    const char *found = NULL;
    for (const char *p = path; *p; p++)
        if (*p == '/' && strncasecmp(p, "/roms/", 6) == 0) found = p + 6;
    if (found) {
        const char *slash = strchr(found, '/');
        if (!slash || slash == found) return 0;
        *start = found;
        *len = (size_t)(slash - found);
        return 1;
    }
    const char *last = strrchr(path, '/');
    if (!last || last == path) return 0;
    const char *prev = last;
    while (prev > path && prev[-1] != '/') prev--;
    if (prev == last) return 0;
    *start = prev;
    *len = (size_t)(last - prev);
    return 1;
}

/* One session line, "start<TAB>seconds<TAB>/path". Returns the path and sets
 * *seconds, or NULL for a damaged line, a short session or a non-game. */
static const char *parse_session(const char *line, long *seconds) {
    const char *tab, *end, *folder;
    size_t len;
    if (parse_number(line, '\t', &tab) < 0) return NULL;
    *seconds = parse_number(tab + 1, '\t', &end);
    if (*seconds < VB_MIN_SECONDS || *seconds > SESSION_MAX_SECONDS) return NULL;
    const char *path = end + 1;
    if (path[0] != '/' || strchr(path, '\t')) return NULL;
    if (!strncasecmp(path, PROGRAM_DIR, sizeof PROGRAM_DIR - 1)) return NULL;
    if (console_folder(path, &folder, &len) && len == 4 &&
        !strncasecmp(folder, "epub", 4)) return NULL;
    return path;
}

typedef struct { uint64_t hash; long seconds; } Game;

/* Returns the game's slot; *is_new says whether it was added now. NULL once
 * GAME_CAP distinct games are tracked and this one is not among them. */
static Game *game_find(Game *table, int *used, uint64_t hash, int *is_new) {
    *is_new = 0;
    for (size_t i = (size_t)hash & (GAME_SLOTS - 1);; i = (i + 1) & (GAME_SLOTS - 1)) {
        if (table[i].hash == hash) return &table[i];
        if (!table[i].hash) {
            if (*used >= GAME_CAP) return NULL;
            (*used)++;
            table[i].hash = hash;
            *is_new = 1;
            return &table[i];
        }
    }
}

/* Power-on marks, oldest first. A smaller mark than earlier ones means the
 * session log was deleted or cut, so those earlier marks are dropped. */
static long load_visits(const char *path, long *marks) {
    long n = 0;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return 0;
    char line[64];
    int bad;
    while (read_line(f, line, sizeof line, &bad)) {
        if (bad || strncmp(line, "boot\t", 5) != 0) continue;
        long mark = parse_number(line + 5, '\0', NULL);
        if (mark < 0) continue;
        while (n && marks[n - 1] > mark) n--;
        if (n == VISIT_CAP) {
            n = VISIT_CAP / 2;
            memmove(marks, marks + VISIT_CAP / 2, (size_t)n * sizeof *marks);
        }
        marks[n++] = mark;
    }
    fclose(f);
    return n;
}

typedef struct {
    int sessions, distinct, consoles;
    uint64_t games[3], folders[3];
} Visit;

static void visit_close(Visit *v, VantaBadges *out) {
    if (v->sessions) out->value[VB_REGULAR]++;
    if (v->distinct >= 3) out->value[VB_HAT_TRICK]++;
    if (v->consoles >= 3) out->value[VB_HOPPER]++;
    memset(v, 0, sizeof *v);
}

typedef struct { long sessions, media, favourites, screenshots; } Marker;

static Marker load_marker(const char *path) {
    Marker m = {0, 0, 0, 0};
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return m;
    char line[64];
    int bad;
    while (read_line(f, line, sizeof line, &bad)) {
        char *space = bad ? NULL : strchr(line, ' ');
        if (!space) continue;
        *space = '\0';
        long v = parse_number(space + 1, '\0', NULL);
        if (v < 0) continue;
        if (!strcmp(line, "sessions")) m.sessions = v;
        else if (!strcmp(line, "media")) m.media = v;
        else if (!strcmp(line, "favourites")) m.favourites = v;
        else if (!strcmp(line, "screenshots")) m.screenshots = v;
    }
    fclose(f);
    return m;
}

static long count_lines(const char *path) {
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return 0;
    char line[LINE_CAP];
    int bad;
    long n = 0;
    while (read_line(f, line, sizeof line, &bad)) n++;
    fclose(f);
    return n;
}

static long count_screenshots(const char *folder) {
    DIR *dir = folder ? opendir(folder) : NULL;
    if (!dir) return 0;
    long n = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *dot = strrchr(entry->d_name, '.');
        if (entry->d_name[0] != '.' && dot &&
            (!strcasecmp(dot, ".bmp") || !strcasecmp(dot, ".png")))
            n++;
    }
    closedir(dir);
    return n;
}

/* Books and videos opened after the first `skip` lines. A log shorter than
 * that was deleted or cut since the reset, so all of it is new. */
static void count_media(const char *path, long skip, VantaBadges *out) {
    if (skip && count_lines(path) < skip) skip = 0;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return;
    char line[LINE_CAP];
    int bad;
    while (read_line(f, line, sizeof line, &bad)) {
        if (skip > 0) { skip--; continue; }
        if (bad) continue;
        if (!strncmp(line, "book\t/", 6)) out->value[VB_BOOKWORM]++;
        else if (!strncmp(line, "video\t/", 7)) out->value[VB_MOVIE]++;
    }
    fclose(f);
}

/* How many since the reset. Fewer than then: some were deleted, so all that
 * are left are new (like a shortened log). */
static long beyond(long now, long then) {
    return now >= then ? now - then : now > 0 ? now : 0;
}

/* Badge Hunter is earned from the other badges' levels. */
static void hunter(VantaBadges *out) {
    long sum = 0;
    for (int b = 0; b < VB_COUNT; b++)
        if (b != VB_HUNTER) sum += out->level[b];
    out->value[VB_HUNTER] = sum;
    out->level[VB_HUNTER] = vanta_level_for(VB_HUNTER, sum);
}

void vanta_compute(const VantaSources *src, VantaBadges *out) {
    memset(out, 0, sizeof *out);
    Marker from = load_marker(src->marker);
    const char *sessions_path = src->sessions, *visits_path = src->visits;
    out->value[VB_CURATOR] = beyond(src->favourites, from.favourites);
    out->value[VB_PHOTO] = beyond(count_screenshots(src->screenshots),
                                  from.screenshots);
    count_media(src->media, from.media, out);
    if (from.sessions && count_lines(sessions_path) < from.sessions)
        from.sessions = 0;
    long present = 0;

    Game *table = calloc(GAME_SLOTS, sizeof *table);
    long *marks = malloc(VISIT_CAP * sizeof *marks);
    FILE *f = sessions_path ? fopen(sessions_path, "r") : NULL;
    if (table && marks && f) {
        long mark_count = load_visits(visits_path, marks);
        long next = 0, index = 0, total = 0, best = 0;
        int used = 0, bad, in_visit = 0;
        uint64_t folders[FOLDER_CAP], previous = 0;
        int folder_count = 0;
        Visit visit;
        char line[LINE_CAP];
        memset(&visit, 0, sizeof visit);

        for (; read_line(f, line, sizeof line, &bad); index++) {
            while (next < mark_count && marks[next] <= index) {
                visit_close(&visit, out);
                in_visit = 1;
                next++;
            }
            if (bad || index < from.sessions) continue;
            long seconds;
            const char *path = parse_session(line, &seconds);
            if (!path) continue;

            uint64_t hash = hash_bytes(path, strlen(path), 0);
            int is_new;
            Game *game = game_find(table, &used, hash, &is_new);
            if (game && is_new && src->total_games > 0 && access(path, F_OK) == 0)
                present++;
            if (game) {
                game->seconds += seconds;
                if (game->seconds > best) best = game->seconds;
                if (!is_new && hash != previous) out->value[VB_COMEBACK]++;
            }
            previous = hash;
            total += seconds;
            out->value[VB_QUICK_DRAW]++;

            const char *folder;
            size_t len;
            if (console_folder(path, &folder, &len)) {
                uint64_t fh = hash_bytes(folder, len, 1);
                int i = 0;
                while (i < folder_count && folders[i] != fh) i++;
                if (i == folder_count && folder_count < FOLDER_CAP)
                    folders[folder_count++] = fh;
                if (in_visit) {
                    int k = 0;
                    while (k < visit.consoles && visit.folders[k] != fh) k++;
                    if (k == visit.consoles && visit.consoles < 3)
                        visit.folders[visit.consoles++] = fh;
                }
            }

            if (in_visit) {
                visit.sessions++;
                int i = 0;
                while (i < visit.distinct && visit.games[i] != hash) i++;
                if (i == visit.distinct && visit.distinct < 3)
                    visit.games[visit.distinct++] = hash;
            }
        }
        visit_close(&visit, out);
        out->value[VB_COLLECTOR] = used;
        out->value[VB_MARATHON] = total / 3600;
        out->value[VB_EXPLORER] = folder_count;
        out->value[VB_CHAMPION] = best / 3600;
    }
    if (f) fclose(f);
    free(table);
    free(marks);

    if (src->total_games > 0) {
        long percent = present * 100 / src->total_games;
        out->value[VB_COMPLETIONIST] = percent > 100 ? 100 : percent;
    }
    for (int b = 0; b < VB_COUNT; b++)
        out->level[b] = vanta_level_for(b, out->value[b]);
    hunter(out);
}

void vanta_each_session(const char *sessions_path,
                        void (*session)(const char *game_path, void *context),
                        void *context) {
    FILE *f = fopen(sessions_path, "r");
    if (!f) return;
    char line[LINE_CAP];
    int bad;
    while (read_line(f, line, sizeof line, &bad)) {
        long seconds;
        const char *path = bad ? NULL : parse_session(line, &seconds);
        if (path) session(path, context);
    }
    fclose(f);
}

void vanta_load_saved(const char *path, int levels[VB_COUNT]) {
    memset(levels, 0, VB_COUNT * sizeof *levels);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[64];
    int bad;
    while (read_line(f, line, sizeof line, &bad)) {
        char *tab = bad ? NULL : strchr(line, '\t');
        if (!tab) continue;
        *tab = '\0';
        long level = parse_number(tab + 1, '\0', NULL);
        if (level < 0) continue;
        if (level > VB_LEVELS) level = VB_LEVELS;
        for (int b = 0; b < VB_COUNT; b++)
            if (!strcmp(line, names[b]) && level > levels[b]) levels[b] = (int)level;
    }
    fclose(f);
}

int vanta_save(const char *path, const int levels[VB_COUNT]) {
    char tmp[512];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    int ok = 1;
    for (int b = 0; b < VB_COUNT; b++)
        if (fprintf(f, "%s\t%d\n", names[b], levels[b]) < 0) ok = 0;
    if (fflush(f) != 0 || fsync(fileno(f)) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) == 0) return 0;
    unlink(tmp);
    return -1;
}

/* Levels that could not be written, so they are not announced again. */
static int unsaved[VB_COUNT];

int vanta_reset(const VantaSources *src, const char *saved_path) {
    char tmp[512];
    if (!src->marker ||
        snprintf(tmp, sizeof tmp, "%s.tmp", src->marker) >= (int)sizeof tmp)
        return -1;
    /* Levels first: if the marker then fails, they are earned again from the
     * logs and nothing is lost. */
    int zero[VB_COUNT] = {0};
    if (vanta_save(saved_path, zero) != 0) return -1;
    memset(unsaved, 0, sizeof unsaved);
    FILE *f = fopen(tmp, "w");
    int ok = f != NULL;
    if (f) {
        ok = fprintf(f, "sessions %ld\nmedia %ld\nfavourites %d\nscreenshots %ld\n",
                     count_lines(src->sessions), count_lines(src->media),
                     src->favourites > 0 ? src->favourites : 0,
                     count_screenshots(src->screenshots)) > 0;
        if (fflush(f) != 0 || fsync(fileno(f)) != 0) ok = 0;
        if (fclose(f) != 0) ok = 0;
    }
    if (ok && rename(tmp, src->marker) != 0) ok = 0;
    if (!ok) unlink(tmp);
    sync();
    return ok ? 0 : -2;
}

unsigned vanta_update(const VantaSources *src, const char *saved_path,
                      VantaBadges *out) {
    int saved[VB_COUNT];
    unsigned gained = 0;
    int rose = 0;
    vanta_compute(src, out);
    vanta_load_saved(saved_path, saved);
    for (int b = 0; b < VB_COUNT; b++) {
        /* Badge Hunter comes last: it counts the kept levels of the others. */
        if (b == VB_HUNTER) hunter(out);
        int known = saved[b] > unsaved[b] ? saved[b] : unsaved[b];
        if (out->level[b] > known) gained |= 1u << b;
        else out->level[b] = known;
        if (out->level[b] > saved[b]) rose = 1;
    }
    if (rose && vanta_save(saved_path, out->level) != 0)
        memcpy(unsaved, out->level, sizeof unsaved);
    return gained;
}
