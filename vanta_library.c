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

void vanta_ellipsis(const char *text, char *out, size_t size, int max_width,
                    VantaMeasure measure, void *context) {
    if (size < 4) {
        if (size) out[0] = '\0';
        return;
    }
    snprintf(out, size, "%s", text);
    if (strlen(text) < size && measure(out, context) <= max_width) return;
    size_t n = strlen(out);
    if (n > size - 4) n = size - 4;
    while (n > 0) {
        while (n > 0 && ((unsigned char)text[n] & 0xc0) == 0x80) n--; /* UTF-8 */
        size_t end = n;
        while (end > 0 && text[end - 1] == ' ') end--;
        memcpy(out, text, end);
        memcpy(out + end, "...", 4);
        if (measure(out, context) <= max_width || n == 0) return;
        n--;
    }
    memcpy(out, "...", 4);
}
