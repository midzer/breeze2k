/* Sound effects, mixed the way the Jaguar's DSP did.
 *
 * No SDL here: audio.c feeds this from its callback, tests call it directly. */
#ifndef BREEZE_MIXER_H
#define BREEZE_MIXER_H

#include "data/assets.h"
#include "game/game.h"

enum { EFFECT_COUNT = 30, POOL_VOICES = 16, DEDICATED_VOICES = 2, ENGINE_VOICES = 2 };

typedef struct {
    const int8_t *data;
    uint32_t length, loop_start, loop_length; /* in samples */
    uint32_t pitch;
} Effect;

typedef struct {
    const Effect *effect; /* NULL when idle */
    uint32_t position;    /* 24.8 */
    uint32_t step;        /* 8.8 samples per DSP tick */
    int priority;
    int gain; /* 256 = full */
    bool loop;
} Voice;

typedef struct {
    Effect effects[EFFECT_COUNT];
    /* The pool, then a voice each for the laser and spike hits, which would
     * otherwise flood it, then the two sustained ones. */
    Voice voices[POOL_VOICES + DEDICATED_VOICES + ENGINE_VOICES];
    Engine engine;
    int engine_base; /* pitch the current engine sound started at */
    double phase;    /* DSP ticks since the last one mixed */
    int previous, current;
} Mixer;

bool mixer_init(Mixer *m, Asset effects);
void mixer_play(Mixer *m, const Sound *sound);
void mixer_engine(Mixer *m, Engine engine, int pitch);
void mixer_silence(Mixer *m);
/* Adds `frames` stereo frames at `rate` Hz; full scale is 32768. */
void mixer_render(Mixer *m, int32_t *out, int frames, int rate);

#endif
