#include "audio/mixer.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

enum { RATE = 44100, SECOND = RATE };
static Mixer mixer;
static int32_t out[SECOND * 2];

static int peak(void) {
    int most = 0;
    for (int i = 0; i < SECOND * 2; i++)
        if (abs(out[i]) > most) most = abs(out[i]);
    return most;
}

static int render_peak(void) {
    memset(out, 0, sizeof out);
    mixer_render(&mixer, out, SECOND, RATE);
    return peak();
}

static int active(void) {
    int n = 0;
    for (size_t i = 0; i < sizeof mixer.voices / sizeof mixer.voices[0]; i++)
        n += mixer.voices[i].effect != NULL;
    return n;
}

int main(void) {
    CHECK(mixer_init(&mixer, ASSET_effects));
    CHECK_EQ(render_peak(), 0);

    /* The shot: 1956 samples at step 278/256 of 14838.7 Hz last 0.12 s. */
    mixer_play(&mixer, &(Sound){5, 1, 0});
    CHECK(render_peak() > 3000);
    int last = 0;
    for (int i = 0; i < SECOND; i++)
        if (out[i * 2]) last = i;
    CHECK(last > SECOND * 11 / 100 && last < SECOND * 13 / 100);
    CHECK_EQ(active(), 0);

    /* Low priorities never displace high ones; equal ones may. */
    for (int i = 0; i < POOL_VOICES; i++) mixer_play(&mixer, &(Sound){22, 101, 0});
    mixer_play(&mixer, &(Sound){5, 1, 0});
    CHECK_EQ(active(), POOL_VOICES);
    for (int i = 0; i < POOL_VOICES; i++) CHECK_EQ(mixer.voices[i].priority, 101);
    for (int i = 0; i < 50; i++) mixer_play(&mixer, &(Sound){11, 1, 0});
    CHECK_EQ(active(), POOL_VOICES + 1);

    /* The engine loops and rises until switched off. */
    mixer_silence(&mixer);
    mixer_engine(&mixer, ENGINE_ZOOM, 10);
    uint32_t step = mixer.voices[POOL_VOICES + DEDICATED_VOICES].step;
    mixer_engine(&mixer, ENGINE_ZOOM, 110);
    CHECK_EQ(mixer.voices[POOL_VOICES + DEDICATED_VOICES].step, step + 100);
    for (int i = 0; i < 5; i++) CHECK(render_peak() > 0);
    mixer_engine(&mixer, ENGINE_OFF, 0);
    render_peak();
    CHECK_EQ(render_peak(), 0);

    CHECK(!mixer_init(&mixer, (Asset){ASSET_effects.data, 1000}));
    return test_failures != 0;
}
