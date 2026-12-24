/* VANTA Parent Zone lock. */
#include "vanta_parent.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ROUNDS 1000

static uint64_t fnv(uint64_t h, const void *data, int n) {
    const uint8_t *p = data;
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}

uint64_t vp_hash(const uint8_t salt[8], const uint8_t code[VP_LENGTH]) {
    uint64_t h = fnv(fnv(1469598103934665603ULL, salt, 8), code, VP_LENGTH);
    for (int i = 0; i < ROUNDS; i++) {
        uint64_t previous = h;
        h = fnv(fnv(fnv(h, &previous, sizeof previous), salt, 8), code, VP_LENGTH);
    }
    return h;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int hex_bytes(const char *text, uint8_t *out, int n) {
    for (int i = 0; i < n; i++) {
        int high = hex(text[2 * i]);
        int low = high < 0 ? -1 : hex(text[2 * i + 1]);
        if (low < 0) return 0;
        out[i] = (uint8_t)(high << 4 | low);
    }
    return 1;
}

int vp_parse(const char *line, VantaSecret *secret) {
    uint8_t hash[8];
    if (strncmp(line, "v1:", 3) || !hex_bytes(line + 3, secret->salt, 8) ||
        line[19] != ':' || !hex_bytes(line + 20, hash, 8)) return 0;
    const char *end = line + 36;
    while (*end == '\r' || *end == '\n') end++;
    if (*end) return 0;
    secret->hash = 0;
    for (int i = 0; i < 8; i++) secret->hash = secret->hash << 8 | hash[i];
    return 1;
}

void vp_format(const VantaSecret *s, char line[VP_LINE]) {
    snprintf(line, VP_LINE, "v1:%02x%02x%02x%02x%02x%02x%02x%02x:%016llx\n",
             s->salt[0], s->salt[1], s->salt[2], s->salt[3], s->salt[4],
             s->salt[5], s->salt[6], s->salt[7], (unsigned long long)s->hash);
}

int vp_load(const char *path, VantaSecret *secret) {
    char line[VP_LINE];
    FILE *f = fopen(path, "r");
    if (!f) return errno == ENOENT ? VP_STORE_ABSENT : VP_STORE_DAMAGED;
    int ok = fgets(line, sizeof line, f) && vp_parse(line, secret);
    fclose(f);
    return ok ? VP_STORE_OK : VP_STORE_DAMAGED;
}

int vp_save(const char *path, const VantaSecret *secret) {
    char line[VP_LINE], tmp[512];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    vp_format(secret, line);
    int ok = fputs(line, f) >= 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) == 0) return 0;
    unlink(tmp);
    return -1;
}

int vp_load_pair(const char *path, const char *backup, VantaSecret secrets[2],
                 int *count) {
    VantaSecret main_code, copy;
    int first = vp_load(path, &main_code), second = vp_load(backup, &copy);
    *count = 0;
    if (first == VP_STORE_OK) secrets[(*count)++] = main_code;
    if (second == VP_STORE_OK) secrets[(*count)++] = copy;
    if (first != VP_STORE_OK && second == VP_STORE_OK) vp_save(path, &copy);
    if (first == VP_STORE_OK && second == VP_STORE_ABSENT)
        vp_save(backup, &main_code);
    if (*count) return VP_STORE_OK;
    return first == VP_STORE_ABSENT && second == VP_STORE_ABSENT
               ? VP_STORE_ABSENT : VP_STORE_DAMAGED;
}

int vp_save_pair(const char *path, const char *backup, const VantaSecret *secret) {
    if (vp_save(path, secret) != 0) return -1;
    if (vp_save(backup, secret) != 0) unlink(backup);
    return 0;
}

void vp_state_save(const char *path, const VantaEntry *e) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%d %lld\n", e->failures, e->locked_until);
    fclose(f);
}

void vp_state_load(const char *path, VantaEntry *e, long long now) {
    int failures;
    long long until;
    FILE *f = fopen(path, "r");
    if (!f) return;
    if (fscanf(f, "%d %lld", &failures, &until) == 2 && failures >= 0 &&
        failures < VP_LOCK_AFTER) {
        if (until > now + VP_WRONG_MS + VP_LOCK_MS)
            until = now + VP_WRONG_MS + VP_LOCK_MS;
        e->failures = failures;
        e->locked_until = until;
    }
    fclose(f);
}

void vp_open(VantaEntry *e, int store, int b_held) {
    e->mode = store == VP_STORE_OK ? VP_ENTER :
              store == VP_STORE_ABSENT ? VP_CREATE : VP_DAMAGED;
    e->count = 0;
    e->red_until = 0;
    e->mismatch = 0;
    e->b_since = 0;
    e->b_ignore = b_held;
    e->b_dot = 0;
}

void vp_tick(VantaEntry *e, long long now) {
    if (e->red_until && now >= e->red_until) {
        e->red_until = 0;
        e->mismatch = 0;
        e->count = 0;
    }
}

/* Add a dot, if the screen is taking any. */
static int add(VantaEntry *e, int button, long long now) {
    vp_tick(e, now);
    if (e->mode == VP_DAMAGED || e->red_until || now < e->locked_until) return 0;
    if (button < 0 || button >= VP_BUTTONS || e->count >= VP_LENGTH) return 0;
    e->code[e->count++] = (uint8_t)button;
    return 1;
}

/* All six dots are in. */
static int check(VantaEntry *e, const VantaSecret *secrets, int count,
                 long long now) {
    if (e->mode == VP_CREATE) {
        memcpy(e->first, e->code, VP_LENGTH);
        e->mode = VP_CONFIRM;
        e->count = 0;
        return VP_NONE;
    }
    if (e->mode == VP_CONFIRM) {
        if (!memcmp(e->first, e->code, VP_LENGTH)) return VP_SAVE;
        e->mode = VP_CREATE; /* start again */
        e->mismatch = 1;
        e->red_until = now + VP_WRONG_MS;
        return VP_MISMATCH;
    }
    for (int i = 0; i < count; i++)
        if (vp_hash(secrets[i].salt, e->code) == secrets[i].hash) {
            e->failures = 0;
            return VP_UNLOCKED;
        }
    e->red_until = now + VP_WRONG_MS;
    if (++e->failures >= VP_LOCK_AFTER) {
        e->failures = 0;
        e->locked_until = now + VP_WRONG_MS + VP_LOCK_MS;
    }
    return VP_WRONG;
}

int vp_press(VantaEntry *e, int button, const VantaSecret *secrets, int count,
             long long now) {
    if (!add(e, button, now) || e->count < VP_LENGTH) return VP_NONE;
    e->b_dot = 0;
    return check(e, secrets, count, now);
}

int vp_b(VantaEntry *e, int held, const VantaSecret *secrets, int count,
         long long now) {
    if (held) {
        if (e->b_ignore) return VP_NONE;
        if (!e->b_since) { /* it goes down */
            e->b_since = now ? now : 1;
            e->b_dot = add(e, VP_B, now);
            return VP_NONE;
        }
        if (now - e->b_since < VP_CANCEL_MS) return VP_NONE;
        e->b_ignore = 1;
        e->b_since = 0;
        if (e->b_dot && e->count) e->count--;
        e->b_dot = 0;
        return VP_CANCEL;
    }
    int complete = e->b_since && !e->b_ignore && e->b_dot && e->count == VP_LENGTH;
    e->b_since = 0;
    e->b_ignore = 0;
    e->b_dot = 0;
    return complete ? check(e, secrets, count, now) : VP_NONE;
}
