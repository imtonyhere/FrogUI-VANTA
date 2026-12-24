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
enum { VP_CREATE, VP_CONFIRM, VP_ENTER, VP_DAMAGED };
enum { VP_CANCEL = -1, VP_NONE, VP_UNLOCKED, VP_SAVE, VP_WRONG, VP_MISMATCH };
/* What the two code files hold. */
enum { VP_STORE_ABSENT, VP_STORE_OK, VP_STORE_DAMAGED };

typedef struct {
    uint8_t salt[8];
    uint64_t hash;
} VantaSecret;

typedef struct {
    int mode;                  /* VP_CREATE, VP_CONFIRM, VP_ENTER, VP_DAMAGED */
    int count;                 /* dots filled */
    uint8_t code[VP_LENGTH], first[VP_LENGTH];
    long long red_until;       /* wrong or mismatched: dots shown red */
    int mismatch;              /* the red dots are a failed confirmation */
    int failures;              /* wrong codes in a row */
    long long locked_until;
    long long b_since;         /* B held since; 0: not held */
    int b_ignore;              /* B was down already, or cancel was sent */
    int b_dot;                 /* the held B put a dot in */
} VantaEntry;

uint64_t vp_hash(const uint8_t salt[8], const uint8_t code[VP_LENGTH]);
/* "v1:<16 hex>:<16 hex>". vp_parse returns 0 for anything else. */
int vp_parse(const char *line, VantaSecret *secret);
void vp_format(const VantaSecret *secret, char line[VP_LINE]);
/* One file: VP_STORE_ABSENT only if it truly is not there. */
int vp_load(const char *path, VantaSecret *secret);
/* Atomic write (tmp + rename). Returns 0 on success. */
int vp_save(const char *path, const VantaSecret *secret);
/* The main file and its backup. VP_STORE_OK: *count codes are in secrets[],
 * any of which unlocks; a missing or damaged main file is rewritten from the
 * backup. VP_STORE_DAMAGED: something is there but unreadable, so it stays
 * locked. VP_STORE_ABSENT: neither exists, a code may be created. */
int vp_load_pair(const char *path, const char *backup, VantaSecret secrets[2],
                 int *count);
/* Write both. 0 if the new code is in force; a backup that cannot be written
 * is removed so that an old code does not stay valid. */
int vp_save_pair(const char *path, const char *backup, const VantaSecret *secret);
/* Wrong-code count and lock-out end, so that restarting the menu keeps them.
 * The times are from a clock that restarts at power-on, like /tmp. */
void vp_state_save(const char *path, const VantaEntry *entry);
void vp_state_load(const char *path, VantaEntry *entry, long long now);

/* Open the code screen with what vp_load_pair said. The wrong-code count and
 * the lock-out are kept. */
void vp_open(VantaEntry *entry, int store, int b_held);
/* One code button. VP_SAVE: a new code is in entry->code. */
int vp_press(VantaEntry *entry, int button, const VantaSecret *secrets,
             int count, long long now);
/* Call every frame: clears the red dots when their time is up. */
void vp_tick(VantaEntry *entry, long long now);
/* B, every frame. Its dot appears as it goes down. Held long enough it takes
 * the dot back and returns VP_CANCEL; a code that B completes is checked when
 * B is let go. */
int vp_b(VantaEntry *entry, int held, const VantaSecret *secrets, int count,
         long long now);

#endif
