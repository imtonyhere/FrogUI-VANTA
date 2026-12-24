/* VANTA Parent Zone lock: a secret sequence of buttons. Pure logic with no
 * FrogUI globals, so it can be unit-tested off the device. Only a salted hash
 * of the sequence is ever stored. */
#ifndef VANTA_PARENT_H
#define VANTA_PARENT_H

#include <stdint.h>

#define VP_LENGTH 6
#define VP_LOCK_AFTER 5    /* wrong codes in a row */
#define VP_LOCK_MS 30000
#define VP_WRONG_MS 800    /* red dots */
#define VP_CANCEL_MS 700   /* holding B this long leaves the screen */
#define VP_LINE 64

enum { VP_UP, VP_DOWN, VP_LEFT, VP_RIGHT, VP_A, VP_B, VP_X, VP_Y, VP_L, VP_R,
       VP_BUTTONS };
enum { VP_CREATE, VP_CONFIRM, VP_ENTER };
enum { VP_NONE, VP_UNLOCKED, VP_SAVE, VP_WRONG, VP_MISMATCH };

typedef struct {
    uint8_t salt[8];
    uint64_t hash;
} VantaSecret;

typedef struct {
    int mode;                  /* VP_CREATE, VP_CONFIRM or VP_ENTER */
    int count;                 /* dots filled */
    uint8_t code[VP_LENGTH], first[VP_LENGTH];
    long long red_until;       /* wrong or mismatched: dots shown red */
    int mismatch;              /* the red dots are a failed confirmation */
    int failures;              /* wrong codes in a row */
    long long locked_until;
    long long b_since;         /* B held since; 0: not held */
    int b_ignore;              /* B was down already, or cancel was sent */
} VantaEntry;

uint64_t vp_hash(const uint8_t salt[8], const uint8_t code[VP_LENGTH]);
/* "v1:<16 hex>:<16 hex>". vp_parse returns 0 for anything else. */
int vp_parse(const char *line, VantaSecret *secret);
void vp_format(const VantaSecret *secret, char line[VP_LINE]);
/* 1 if a valid code is stored; a missing or damaged file counts as none. */
int vp_load(const char *path, VantaSecret *secret);
/* Atomic write (tmp + rename). Returns 0 on success. */
int vp_save(const char *path, const VantaSecret *secret);

/* Open the code screen. The wrong-code count and the lock-out are kept. */
void vp_open(VantaEntry *entry, int have_secret, int b_held);
/* One code button. VP_SAVE: a new code is in entry->code. */
int vp_press(VantaEntry *entry, int button, const VantaSecret *secret,
             long long now);
/* Call every frame: clears the red dots when their time is up. */
void vp_tick(VantaEntry *entry, long long now);
/* B: returns 1 when a short press ends (it is a code button), -1 once when it
 * has been held long enough to cancel, else 0. */
int vp_b(VantaEntry *entry, int held, long long now);

#endif
