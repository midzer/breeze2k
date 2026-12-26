#include "audio/audio.h"

#include "audio/mixer.h"

#include <SDL.h>
#include <xmp.h>

enum { RATE = 44100, BLOCK = 512, FADE_FRAMES = RATE * 50 / 60, VOLUME_MAX = 10, MUSIC_GAIN = 180 };

static struct {
    SDL_AudioDeviceID device;
    Mixer mixer;
    int32_t mix[BLOCK * 2];
    int effects_volume, music_volume;
    /* Music. The callback plays `player`; tune changes swap it under the lock. */
    xmp_context player;
    int tune, wanted;
    int fade; /* frames left of the fade-out */
} audio = {.effects_volume = VOLUME_MAX, .music_volume = VOLUME_MAX};

static const Asset *const TUNES[] = {
    [TUNE_TITLE] = &ASSET_tune13,     [TUNE_WARP] = &ASSET_tune1,
    [TUNE_TUNNEL] = &ASSET_tune3,     [TUNE_LEVEL] = &ASSET_rave4,
    [TUNE_LEVEL + 1] = &ASSET_tune7,  [TUNE_LEVEL + 2] = &ASSET_tune5,
    [TUNE_LEVEL + 3] = &ASSET_tune12,
};

static void SDLCALL callback(void *unused, Uint8 *stream, int bytes) {
    (void)unused;
    int16_t *out = (int16_t *)(void *)stream;
    for (int left = bytes / 4; left > 0;) {
        int frames = SDL_min(left, BLOCK);
        SDL_memset(audio.mix, 0, sizeof audio.mix);
        mixer_render(&audio.mixer, audio.mix, frames, RATE);
        SDL_memset(out, 0, (size_t)frames * 4);
        if (audio.player) xmp_play_buffer(audio.player, out, frames * 4, 0);
        int music = audio.music_volume * MUSIC_GAIN / VOLUME_MAX;
        if (audio.wanted != audio.tune) {
            music = (int)((int64_t)music * audio.fade / FADE_FRAMES);
            audio.fade = SDL_max(audio.fade - frames, 0);
        }
        for (int i = 0; i < frames * 2; i++) {
            int value = (audio.mix[i] * audio.effects_volume / VOLUME_MAX + out[i] * music / 256);
            out[i] = (int16_t)SDL_clamp(value, -32768, 32767);
        }
        out += frames * 2;
        left -= frames;
    }
}

void audio_init(void) {
    if (!mixer_init(&audio.mixer, ASSET_effects)) {
        SDL_Log("The sound data is damaged");
        return;
    }
    SDL_AudioSpec want = {0};
    want.freq = RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
#ifdef __EMSCRIPTEN__
    want.samples = 2048; /* sound shares a thread with the game there */
#else
    want.samples = BLOCK;
#endif
    want.callback = callback;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        audio.device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (!audio.device) SDL_Log("Playing without sound: %s", SDL_GetError());
    else SDL_PauseAudioDevice(audio.device, 0);
}

void audio_pause(bool pause) {
    if (audio.device) SDL_PauseAudioDevice(audio.device, pause);
}

static void free_player(xmp_context player) {
    if (!player) return;
    xmp_end_player(player);
    xmp_release_module(player);
    xmp_free_context(player);
}

void audio_shutdown(void) {
    if (!audio.device) return;
    SDL_CloseAudioDevice(audio.device);
    audio.device = 0;
    free_player(audio.player);
    audio.player = NULL;
}

static xmp_context load_tune(int tune) {
    if (tune == TUNE_NONE) return NULL;
    xmp_context player = xmp_create_context();
    if (!player) return NULL;
    if (xmp_load_module_from_memory(player, TUNES[tune]->data, (long)TUNES[tune]->size) == 0) {
        if (xmp_start_player(player, RATE, 0) == 0) {
            xmp_set_player(player, XMP_PLAYER_MIX, 40); /* the Amiga's full separation tires */
            return player;
        }
        xmp_release_module(player);
    }
    xmp_free_context(player);
    SDL_Log("Cannot play tune %d", tune);
    return NULL;
}

/* Swaps tunes once the old one has faded out. */
static void change_tune(void) {
    SDL_LockAudioDevice(audio.device);
    bool ready = audio.tune != audio.wanted && (!audio.player || audio.fade == 0);
    SDL_UnlockAudioDevice(audio.device);
    if (!ready) return;
    xmp_context next = load_tune(audio.wanted); /* slow, so not under the lock */
    SDL_LockAudioDevice(audio.device);
    xmp_context old = audio.player;
    audio.player = next;
    audio.tune = audio.wanted;
    SDL_UnlockAudioDevice(audio.device);
    free_player(old);
}

void audio_update(const Game *g) {
    if (!audio.device) return;
    SDL_LockAudioDevice(audio.device);
    for (int i = 0; g && i < g->sound_count; i++) mixer_play(&audio.mixer, &g->sounds[i]);
    mixer_engine(&audio.mixer, g ? g->engine : ENGINE_OFF, g ? g->engine_pitch : 0);
    SDL_UnlockAudioDevice(audio.device);
}

void audio_tune(int tune) {
    if (!audio.device) return;
    if (tune != audio.wanted) {
        SDL_LockAudioDevice(audio.device);
        audio.wanted = tune;
        audio.fade = FADE_FRAMES;
        SDL_UnlockAudioDevice(audio.device);
    }
    change_tune();
}

int audio_level_tune(int level) { return TUNE_LEVEL + (level >> 4) % 4; }

void audio_volumes(int effects, int music) {
    if (audio.device) SDL_LockAudioDevice(audio.device);
    audio.effects_volume = SDL_clamp(effects, 0, VOLUME_MAX);
    audio.music_volume = SDL_clamp(music, 0, VOLUME_MAX);
    if (audio.device) SDL_UnlockAudioDevice(audio.device);
}
