#include "audio/mixer.h"

#include <string.h>

/* The DSP's output rate: its clock over 64 bits per frame and SCLK 27. */
static const double DSP_RATE = 26590906.0 / (64 * 28);

enum { SOUND_LASER = 11, SOUND_SPIKE = 13, LOUD_PRIORITY = 100 };
enum { GAIN_NORMAL = 60, GAIN_LASER = 36, GAIN_LOUD = 110, GAIN_ENGINE = 40 };

static uint32_t read_u32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

bool mixer_init(Mixer *m, Asset asset) {
    memset(m, 0, sizeof *m);
    uint32_t at = 0;
    for (int i = 0; i < EFFECT_COUNT; i++) {
        if (asset.size - at < 16) return false;
        const uint8_t *p = asset.data + at;
        Effect *e = &m->effects[i];
        *e = (Effect){(const int8_t *)p + 16, read_u32(p + 4), read_u32(p + 8), read_u32(p + 12),
                      read_u32(p)};
        at += 16;
        if (e->length > asset.size - at || e->loop_start + e->loop_length > e->length) return false;
        at += (e->length + 3) & ~3u;
    }
    return true;
}

/* PLAYFX2 scaled pitches to its clock. */
static uint32_t step_for(int pitch) {
    int step = pitch * 28 / 43;
    return step > 0 ? (uint32_t)step : 1;
}

static void start(Mixer *m, Voice *v, int id, int priority, int pitch, int gain) {
    const Effect *e = &m->effects[id];
    *v = (Voice){e, 0, step_for(pitch ? pitch : (int)e->pitch), priority, gain, false};
}

void mixer_play(Mixer *m, const Sound *s) {
    if (s->id >= EFFECT_COUNT) return;
    int gain = s->id == SOUND_LASER           ? GAIN_LASER
               : s->priority >= LOUD_PRIORITY ? GAIN_LOUD
                                              : GAIN_NORMAL;
    Voice *voice = NULL;
    if (s->id == SOUND_LASER || s->id == SOUND_SPIKE) {
        voice = &m->voices[POOL_VOICES + (s->id == SOUND_SPIKE)];
    } else {
        int lowest = s->priority + 1;
        for (int i = 0; i < POOL_VOICES; i++) {
            Voice *v = &m->voices[i];
            int priority = v->effect ? v->priority : -1;
            if (priority < lowest) lowest = priority, voice = v;
        }
    }
    if (voice) start(m, voice, s->id, s->priority, s->pitch, gain);
}

/* `zoomon`, `yeson` and their pitch changes, which add to the step directly. */
void mixer_engine(Mixer *m, Engine engine, int pitch) {
    static const struct {
        uint8_t id[2];
        int16_t pitch[2]; /* 0: the effect's own */
        int8_t slope[2];
        bool loop;
    } ENGINES[] = {
        [ENGINE_ZOOM] = {{0, 2}, {10, 20}, {1, 1}, true},
        [ENGINE_YES] = {{23, 23}, {0, 0}, {1, 1}, true},
        [ENGINE_CAPTURE] = {{25, 25}, {0, 0}, {1, 2}, false},
    };
    Voice *voices = &m->voices[POOL_VOICES + DEDICATED_VOICES];
    if (engine != m->engine) {
        m->engine = engine;
        m->engine_base = pitch;
        for (int i = 0; i < ENGINE_VOICES; i++) {
            voices[i].effect = NULL;
            if (engine == ENGINE_OFF) continue;
            start(m, &voices[i], ENGINES[engine].id[i], 0, ENGINES[engine].pitch[i],
                  engine == ENGINE_ZOOM ? GAIN_ENGINE : GAIN_NORMAL);
            voices[i].loop = ENGINES[engine].loop;
        }
    }
    if (engine == ENGINE_OFF) return;
    for (int i = 0; i < ENGINE_VOICES; i++) {
        int base = ENGINES[engine].pitch[i];
        int step = (int)step_for(base ? base : (int)m->effects[ENGINES[engine].id[i]].pitch) +
                   (pitch - m->engine_base) * ENGINES[engine].slope[i];
        voices[i].step = step > 0 ? (uint32_t)step : 1;
    }
}

void mixer_silence(Mixer *m) {
    memset(m->voices, 0, sizeof m->voices);
    m->engine = ENGINE_OFF;
}

/* One DSP tick. Like the original, effects are not interpolated. */
static int mix_tick(Mixer *m) {
    int sum = 0;
    for (size_t i = 0; i < sizeof m->voices / sizeof m->voices[0]; i++) {
        Voice *v = &m->voices[i];
        if (!v->effect) continue;
        v->position += v->step;
        uint32_t index = v->position >> 8, end = v->effect->loop_start + v->effect->loop_length;
        if (v->loop && v->effect->loop_length) {
            while (index >= end) {
                v->position -= v->effect->loop_length << 8;
                index -= v->effect->loop_length;
            }
        } else if (index >= v->effect->length) {
            v->effect = NULL;
            continue;
        }
        sum += v->effect->data[index] * v->gain;
    }
    return sum;
}

void mixer_render(Mixer *m, int32_t *out, int frames, int rate) {
    double advance = DSP_RATE / rate;
    for (int i = 0; i < frames; i++) {
        m->phase += advance;
        while (m->phase >= 1) {
            m->phase -= 1;
            m->previous = m->current;
            m->current = mix_tick(m);
        }
        int value = m->previous + (int)((m->current - m->previous) * m->phase);
        *out++ += value;
        *out++ += value;
    }
}
