/* Sound output. Every call is safe, and silent, without an audio device. */
#ifndef BREEZE_AUDIO_H
#define BREEZE_AUDIO_H

#include "game/game.h"

typedef enum {
    TUNE_NONE,
    TUNE_TITLE,
    TUNE_WARP, /* gates and rings */
    TUNE_TUNNEL,
    TUNE_LEVEL, /* plus 0-3; use audio_level_tune */
} Tune;

void audio_init(void);
void audio_shutdown(void);
void audio_pause(bool pause);
void audio_update(const Game *g); /* after each tick: its sounds and engine; NULL for silence */
void audio_tune(int tune);        /* fades to another tune; repeating a call does nothing */
int audio_level_tune(int level);
void audio_volumes(int effects, int music); /* 0-10 */

#endif
