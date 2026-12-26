/* What outlives the program: settings, high scores and Keys. */
#ifndef BREEZE_STORE_H
#define BREEZE_STORE_H

#include "game/game.h"

#include <stdbool.h>
#include <stdint.h>

enum { SCORES_KEPT = 10, KEYS_KEPT = 6, INITIALS = 3, VOLUME_STEPS = 10 };

typedef struct {
    char initials[INITIALS + 1];
    uint32_t score;
} ScoreEntry;

/* A Key remembers the last odd web a player reached beyond the 17th and lets
 * them start there. */
typedef struct {
    char initials[INITIALS + 1];     /* empty: slot is free */
    uint8_t level[DIFFICULTY_COUNT]; /* from 0; 0 if none */
} PlayerKey;

typedef struct {
    Difficulty difficulty;
    int effects, music; /* volumes, 0 to VOLUME_STEPS */
    bool fullscreen;
    bool low_detail;
    int player;                                       /* index into keys, or -1 */
    ScoreEntry scores[DIFFICULTY_COUNT][SCORES_KEPT]; /* best first */
    PlayerKey keys[KEYS_KEPT];
} Store;

void store_defaults(Store *s);
/* Starts from the defaults and skips damaged lines. False if there is no file. */
bool store_load(Store *s, const char *path);
bool store_save(const Store *s, const char *path);

int store_rank(const Store *s, uint32_t score); /* place in the table, or -1 */
void store_add_score(Store *s, uint32_t score, const char *initials);
bool store_earns_key(const Store *s, int level); /* for having reached this level */
void store_add_key(Store *s, int level, const char *initials);
int store_last_start(const Store *s); /* highest level the player may start from */

#endif
