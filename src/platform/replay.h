/* Recorded input: replaying it repeats a game exactly. */
#ifndef BREEZE_REPLAY_H
#define BREEZE_REPLAY_H

#include <stdbool.h>
#include <stdint.h>

/* File: "BRZ2", the level, the difficulty (plus 128 to start in a bonus zone), then pairs of
 * (buttons, ticks held). */
typedef struct {
    uint8_t *data;
    long size, position;
    int level, difficulty;
    bool warp;
    unsigned buttons; /* of the current pair, */
    int held;         /* and its ticks left */
} Replay;

bool replay_load(Replay *r, const char *path);
void replay_free(Replay *r);
/* The buttons for the next tick; false at the end. */
bool replay_next(Replay *r, unsigned *buttons);

typedef struct {
    void *file;
    unsigned buttons;
    int held;
} Recorder;

bool recorder_open(Recorder *r, const char *path, int level, int difficulty, bool warp);
void recorder_add(Recorder *r, unsigned buttons);
bool recorder_close(Recorder *r);

#endif
