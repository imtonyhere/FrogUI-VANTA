/* VANTA Home: focus movement, tile names and colours. */
#include "vanta_home.h"

#include <string.h>

static int tiles_shown(int recents) {
    return recents > 0 ? recents + 1 : 0; /* the games, then "All" */
}

void vanta_home_clamp(VantaFocus *f, int recents) {
    int tiles = tiles_shown(recents);
    if (f->card < 0 || f->card >= VH_CARDS) f->card = 0;
    if (f->tile >= tiles) f->tile = tiles - 1;
    if (f->tile < 0) f->tile = 0;
    if (f->row < VH_ROW_CARDS || f->row > VH_ROW_POWER ||
        (f->row == VH_ROW_RECENT && !tiles))
        f->row = VH_ROW_CARDS;
}

int vanta_home_move(VantaFocus *f, int key, int recents) {
    vanta_home_clamp(f, recents);
    VantaFocus before = *f;
    int tiles = tiles_shown(recents);
    if (f->row == VH_ROW_POWER) {
        if (key == VH_DOWN) f->row = tiles ? VH_ROW_RECENT : VH_ROW_CARDS;
    } else {
        int *position = f->row == VH_ROW_RECENT ? &f->tile : &f->card;
        int last = (f->row == VH_ROW_RECENT ? tiles : VH_CARDS) - 1;
        if (key == VH_LEFT && *position > 0) (*position)--;
        else if (key == VH_RIGHT && *position < last) (*position)++;
        else if (key == VH_UP) {
            if (f->row == VH_ROW_CARDS && tiles) {
                f->row = VH_ROW_RECENT;
                f->tile = 0;
            } else {
                f->row = VH_ROW_POWER;
            }
        } else if (key == VH_DOWN) {
            f->row = VH_ROW_CARDS;
        }
    }
    return f->row != before.row || f->card != before.card || f->tile != before.tile;
}

/* Copy the next word, upper-cased, into out. Returns 0 when none is left. */
static int next_word(const char **p, char out[VH_LINE_CAP]) {
    const char *s = *p;
    size_t n = 0;
    while (*s == ' ' || *s == '_') s++;
    if (!*s) return 0;
    for (; *s && *s != ' ' && *s != '_'; s++)
        if (n + 1 < VH_LINE_CAP)
            out[n++] = *s >= 'a' && *s <= 'z' ? (char)(*s - 'a' + 'A') : *s;
    out[n] = '\0';
    *p = s;
    return 1;
}

/* Shorten to max_width without splitting a UTF-8 character; keeps one. */
static void fit_word(char *word, int max_width, VantaMeasure measure, void *context) {
    size_t n = strlen(word);
    while (n > 1 && measure(word, context) > max_width) {
        do n--; while (n > 0 && ((unsigned char)word[n] & 0xc0) == 0x80);
        if (!n) return;
        word[n] = '\0';
    }
}

int vanta_wrap(const char *name, char lines[VH_NAME_LINES][VH_LINE_CAP],
               int max_width, VantaMeasure measure, void *context) {
    char word[VH_LINE_CAP], joined[VH_LINE_CAP * 2];
    int count = 0;
    while (next_word(&name, word)) {
        fit_word(word, max_width, measure, context);
        if (count) {
            size_t n = strlen(lines[count - 1]), w = strlen(word);
            if (n + 1 + w < VH_LINE_CAP) {
                memcpy(joined, lines[count - 1], n);
                joined[n] = ' ';
                memcpy(joined + n + 1, word, w + 1);
                if (measure(joined, context) <= max_width) {
                    memcpy(lines[count - 1], joined, n + w + 2);
                    continue;
                }
            }
        }
        if (count == VH_NAME_LINES) break;
        memcpy(lines[count++], word, strlen(word) + 1);
    }
    return count;
}

int vanta_widest_word(const char *name, VantaMeasure measure, void *context) {
    char word[VH_LINE_CAP];
    int widest = 0;
    while (next_word(&name, word)) {
        int w = measure(word, context);
        if (w > widest) widest = w;
    }
    return widest;
}

int vanta_is_game(const char *core, const char *path, int app_folder,
                  const char *const *app_cores) {
    if (!path[0] || app_folder || strstr(path, "/cubegm/")) return 0;
    for (; *app_cores; app_cores++)
        if (!strcmp(core, *app_cores)) return 0;
    return 1;
}

unsigned vanta_name_colour(const char *name, unsigned count) {
    uint32_t h = 2166136261u; /* FNV-1a */
    for (; *name; name++) h = (h ^ (unsigned char)*name) * 16777619u;
    return count ? h % count : 0;
}
