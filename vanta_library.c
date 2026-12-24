/* VANTA Game Library: list and grid focus, scrolling, names, play time. */
#include "vanta_library.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

int vanta_scroll(int selected, int first, int visible, int total) {
    if (selected < first) first = selected;
    if (selected >= first + visible) first = selected - visible + 1;
    if (first > total - visible) first = total - visible;
    return first < 0 ? 0 : first;
}

int vanta_list_move(int index, int total, int key) {
    if (key == VH_UP && index > 0) index--;
    else if (key == VH_DOWN && index + 1 < total) index++;
    return index;
}

int vanta_grid_move(int index, int total, int key) {
    if (total <= 0) return VL_TO_LIST;
    int column = index % VL_COLS;
    if (key == VH_LEFT) return column ? index - 1 : VL_TO_LIST;
    if (key == VH_RIGHT && column + 1 < VL_COLS && index + 1 < total) return index + 1;
    if (key == VH_UP && index >= VL_COLS) return index - VL_COLS;
    if (key == VH_DOWN) {
        if (index + VL_COLS < total) return index + VL_COLS;
        if (index / VL_COLS < (total - 1) / VL_COLS) return total - 1;
    }
    return index;
}

void vanta_play_time(long seconds, char *out, size_t size) {
    if (seconds <= 0) snprintf(out, size, "Not played");
    else if (seconds < 60) snprintf(out, size, "<1m");
    else if (seconds < 3600) snprintf(out, size, "%ldm", seconds / 60);
    else snprintf(out, size, "%ldh %ldm", seconds / 3600, seconds % 3600 / 60);
}

void vanta_title(const char *path, int is_dir, char *out, size_t size) {
    const char *slash = strrchr(path, '/');
    snprintf(out, size, "%s", slash ? slash + 1 : path);
    if (is_dir) return;
    size_t n = strlen(out);
    if (n > 7 && !strcasecmp(out + n - 7, ".p8.png")) {
        out[n - 7] = '\0';
        return;
    }
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

/* The first n bytes (not splitting a UTF-8 character, no trailing space),
 * then "...". */
static void cut_at(const char *text, size_t n, char *out) {
    while (n > 0 && ((unsigned char)text[n] & 0xc0) == 0x80) n--;
    while (n > 0 && text[n - 1] == ' ') n--;
    memcpy(out, text, n);
    memcpy(out + n, "...", 4);
}

void vanta_ellipsis(const char *text, char *out, size_t size, int max_width,
                    VantaMeasure measure, void *context) {
    if (size < 4) {
        if (size) out[0] = '\0';
        return;
    }
    size_t length = strlen(text);
    snprintf(out, size, "%s", text);
    if (length < size && measure(out, context) <= max_width) return;
    size_t low = 0, high = length > size - 4 ? size - 4 : length;
    while (low < high) { /* the longest cut that fits */
        size_t middle = (low + high + 1) / 2;
        cut_at(text, middle, out);
        if (measure(out, context) <= max_width) low = middle;
        else high = middle - 1;
    }
    cut_at(text, low, out);
}

int vanta_favourite_action(int path_index, int name_taken, int count, int max) {
    if (path_index >= 0) return VL_FAV_REMOVE;
    if (name_taken) return VL_FAV_NAME_TAKEN;
    return count >= max ? VL_FAV_FULL : VL_FAV_ADD;
}

int vanta_art_folder(const char *name) {
    return !strcasecmp(name, "Imgs") || !strcasecmp(name, "images") ||
           !strcasecmp(name, ".res");
}

int vanta_search_hidden(const char *relative, int have_ports) {
    static const char *const data_only[] = {
        "diablo", "duke3d", "mcpe", "openclaw", "undertale", "classicube"
    };
    static const char *const not_games[] = {".csv", ".txt", ".xml", ".jpg", ".png"};
    const char *slash = strchr(relative, '/');
    size_t first = slash ? (size_t)(slash - relative) : 0;
    const char *name = strrchr(relative, '/');
    name = name ? name + 1 : relative;
    size_t n = strlen(name);
    const char *dot = strrchr(name, '.');

    if (first == 4 && !strncasecmp(relative, "menu", 4)) return 1;
    if (first == 5 && !strncasecmp(relative, "ports", 5)) /* launchers only */
        return strchr(slash + 1, '/') != NULL || !dot || strcasecmp(dot, ".sh") != 0;
    if (have_ports && first)
        for (size_t i = 0; i < sizeof data_only / sizeof data_only[0]; i++)
            if (strlen(data_only[i]) == first &&
                !strncasecmp(relative, data_only[i], first)) return 1;
    if (n >= 7 && !strcasecmp(name + n - 7, ".p8.png")) return 0;
    for (size_t i = 0; dot && i < sizeof not_games / sizeof not_games[0]; i++)
        if (!strcasecmp(dot, not_games[i])) return 1;
    return 0;
}

VantaStat *vanta_stat(VantaStat *table, const char *path, int add) {
    unsigned long long hash = 1469598103934665603ULL;
    for (const char *p = path; *p; p++)
        hash = (hash ^ (unsigned char)*p) * 1099511628211ULL;
    if (!hash) hash = 1;
    for (size_t i = 0; i < VL_STATS; i++) {
        VantaStat *entry = &table[((size_t)hash + i) & (VL_STATS - 1)];
        if (entry->hash == hash) return entry;
        if (!entry->hash) {
            if (!add) return NULL;
            entry->hash = hash;
            return entry;
        }
    }
    return NULL;
}
