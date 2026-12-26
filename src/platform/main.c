/* Window, main loop and process lifetime.
 *
 * Everything per-frame happens in frame(), which never blocks except for vsync,
 * so a browser can call it from requestAnimationFrame. */
#include "audio/audio.h"
#include "front/front.h"
#include "platform/input.h"
#include "platform/options.h"
#include "platform/replay.h"
#include "platform/timestep.h"
#include "render/art.h"
#include "render/batch.h"
#include "render/feedback.h"
#include "render/gl.h"
#include "render/screens.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef __EMSCRIPTEN__
#include "platform/web.h"
#include <emscripten.h>
#endif

static struct {
    Options options;
    SDL_Window *window;
    SDL_GLContext context;
    Timestep timestep;
    Front front;
    char *store_path; /* NULL keeps nothing */
    Replay replay;
    Recorder recorder;
    uint64_t last_counter;
    int ticks;
    bool started, running, failed;
    struct {
        uint64_t since;
        int frames, ticks;
        double cpu_ms, worst_ms;
    } stats;
} app;

static double ms_between(uint64_t from, uint64_t to) {
    return (double)(to - from) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static bool save_ppm(const char *path, int width, int height) {
    uint8_t *pixels = malloc((size_t)width * height * 4);
    FILE *f = pixels ? fopen(path, "wb") : NULL;
    bool ok = f != NULL;
    if (f) {
        gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
        gl.ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        fprintf(f, "P6\n%d %d\n255\n", width, height);
        for (int y = height - 1; y >= 0; y--)
            for (int x = 0; x < width; x++) fwrite(pixels + (y * width + x) * 4, 1, 3, f);
        ok = !ferror(f);
        ok = fclose(f) == 0 && ok;
    }
    free(pixels);
    if (!ok) SDL_Log("Cannot write %s", path);
    return ok;
}

/* Brings the window and the sound in line with the settings, and saves them. */
static void apply_settings(void) {
    const Store *s = &app.front.store;
#ifdef __EMSCRIPTEN__
    if (web_is_fullscreen() != s->fullscreen) web_set_fullscreen(s->fullscreen);
#else
    bool on = SDL_GetWindowFlags(app.window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (on != s->fullscreen)
        SDL_SetWindowFullscreen(app.window, on ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
#endif
    audio_volumes(s->effects, s->music);
    if (app.store_path && !store_save(s, app.store_path))
        SDL_Log("Cannot write %s", app.store_path);
#ifdef __EMSCRIPTEN__
    if (app.store_path) web_keep_file(app.store_path);
#endif
    app.front.changed = false;
}

static void handle_events(void) {
    SDL_Event e;
#ifdef __EMSCRIPTEN__
    app.front.store.fullscreen = web_is_fullscreen();
#endif
    while (SDL_PollEvent(&e)) {
        bool typing = app.front.screen == SCREEN_INITIALS;
        if (e.type == SDL_QUIT) app.running = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST &&
            !app.options.replay)
            front_pause(&app.front);
        if (e.type == SDL_TEXTINPUT && !e.text.text[1]) front_letter(&app.front, e.text.text[0]);
        if (e.type == SDL_KEYDOWN && !e.key.repeat && !typing &&
            e.key.keysym.scancode == SDL_SCANCODE_F) {
            app.front.store.fullscreen = !app.front.store.fullscreen;
            app.front.changed = true;
        }
        front_nav(&app.front, input_nav(&e, typing));
    }
#ifdef __EMSCRIPTEN__
    for (Nav nav; (nav = web_touch_nav(front_plays(&app.front))) != NAV_NONE;)
        front_nav(&app.front, nav);
#endif
    if (app.front.changed) apply_settings();
    if (app.front.quit) app.running = false;
}

static void log_stats(uint64_t start, uint64_t drawn, int ticks) {
    double cpu = ms_between(start, drawn);
    app.stats.frames++;
    app.stats.ticks += ticks;
    app.stats.cpu_ms += cpu;
    app.stats.worst_ms = SDL_max(app.stats.worst_ms, cpu);
    double elapsed = ms_between(app.stats.since, drawn);
    if (elapsed < 1000) return;
    BatchStats batch = batch_stats();
    SDL_Log("%.1f fps, %d ticks, cpu %.2f ms (worst %.2f), %d draws, %d vertices",
            app.stats.frames * 1000 / elapsed, app.stats.ticks, app.stats.cpu_ms / app.stats.frames,
            app.stats.worst_ms, batch.draws, batch.vertices);
    SDL_zero(app.stats);
    app.stats.since = drawn;
}

static int wanted_tune(const Front *f) {
    if (f->screen != SCREEN_PLAYING && f->screen != SCREEN_PAUSED) return TUNE_TITLE;
    if (f->game.state != STATE_WARP) return audio_level_tune(f->game.level);
    return f->game.warp.zone == ZONE_TUNNEL ? TUNE_TUNNEL : TUNE_WARP;
}

static void tick(void) {
    Front *f = &app.front;
    unsigned buttons = input_buttons();
#ifdef __EMSCRIPTEN__
    buttons |= web_touch_buttons();
#endif
    bool plays = front_plays(f);
    if (plays) {
        if (app.options.replay && !replay_next(&app.replay, &buttons)) {
            app.running = false;
            return;
        }
        recorder_add(&app.recorder, buttons);
    }
    front_tick(f, buttons);
    audio_update(plays ? &f->game : NULL);
    audio_tune(wanted_tune(f));
    app.ticks++;
}

static void stop(void) {
    if (app.started) {
        feedback_shutdown();
        batch_shutdown();
        audio_shutdown();
    }
    if (!recorder_close(&app.recorder)) app.failed = true;
    replay_free(&app.replay);
    input_shutdown();
    SDL_free(app.store_path);
    if (app.context) SDL_GL_DeleteContext(app.context);
    if (app.window) SDL_DestroyWindow(app.window);
    SDL_Quit();
}

static void frame(void) {
    uint64_t now = SDL_GetPerformanceCounter();
    int ticks = timestep_advance(&app.timestep, ms_between(app.last_counter, now) / 1000);
    app.last_counter = now;
    if (app.options.screenshot) {
        /* Captures must not depend on how fast this machine is. Feedback effects
         * need some frames before the last one, but not the whole game. */
        enum { LEAD_IN = 120 };
        ticks = SDL_max(app.options.ticks - app.ticks - LEAD_IN, 1);
    }

    handle_events();
    for (int i = 0; i < ticks && app.running; i++) tick();

    int width, height;
    SDL_GL_GetDrawableSize(app.window, &width, &height);
    batch_begin(width, height);
    screens_draw(&app.front);
    batch_end();
    if (app.options.stats) log_stats(now, SDL_GetPerformanceCounter(), ticks);

    if (app.options.ticks && app.ticks >= app.options.ticks) {
        if (app.options.screenshot) app.failed = !save_ppm(app.options.screenshot, width, height);
        app.running = false;
    }
    SDL_GL_SwapWindow(app.window);
}

#ifdef __EMSCRIPTEN__
static void web_frame(void) {
    frame();
    if (app.running) return;
    emscripten_cancel_main_loop();
    stop();
    emscripten_force_exit(app.failed); /* tells the page */
}
#endif

static void load_store(void) {
    char *folder = SDL_GetPrefPath("", "breeze2k");
    if (folder) {
        size_t size = SDL_strlen(folder) + sizeof "breeze2k.txt";
        app.store_path = SDL_malloc(size);
        if (app.store_path) SDL_snprintf(app.store_path, size, "%sbreeze2k.txt", folder);
        SDL_free(folder);
    }
#ifdef __EMSCRIPTEN__
    if (app.store_path) web_restore_file(app.store_path);
#endif
    if (app.store_path) store_load(&app.front.store, app.store_path);
    else store_defaults(&app.front.store);
}

static bool start(void) {
    const Options *o = &app.options;
    /* Replays and captures neither depend on the player's settings nor change them. */
    if (o->replay || o->screenshot) store_defaults(&app.front.store);
    else load_store();
#ifdef __EMSCRIPTEN__
    app.front.store.fullscreen = false; /* browsers want to be asked each time */
    app.front.no_quit = true;
#endif
    if (o->fullscreen) app.front.store.fullscreen = true;
    if (o->difficulty >= 0) app.front.store.difficulty = (Difficulty)o->difficulty;
    front_init(&app.front);

    Difficulty difficulty = app.front.store.difficulty;
    if (o->replay) {
        if (!replay_load(&app.replay, o->replay)) {
            SDL_Log("Cannot read %s", o->replay);
            return false;
        }
        front_practice(&app.front, app.replay.level, (Difficulty)app.replay.difficulty,
                       app.replay.warp);
    } else if (o->level || o->warp || o->record) {
        int level = o->level ? o->level - 1 : 0;
        if (o->record &&
            !recorder_open(&app.recorder, o->record, level, (int)difficulty, o->warp)) {
            SDL_Log("Cannot write %s", o->record);
            return false;
        }
        front_practice(&app.front, level, difficulty, o->warp);
    }
    return true;
}

static bool create_window(void) {
#ifdef BREEZE_GLES2
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#endif
    /* Drawing is back to front, so no depth or stencil buffer is needed. */
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    uint32_t flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (app.front.store.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (app.options.screenshot) flags |= SDL_WINDOW_HIDDEN;
    app.window = SDL_CreateWindow("Breeze 2K", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  app.options.width, app.options.height, flags);
    if (app.window) app.context = SDL_GL_CreateContext(app.window);
    if (!app.context) {
        SDL_Log("Cannot create an OpenGL window: %s", SDL_GetError());
        return false;
    }
    if (!gl_load()) return false;
    SDL_Log("%s, %s", (const char *)gl.GetString(GL_RENDERER),
            (const char *)gl.GetString(GL_VERSION));
#ifndef __EMSCRIPTEN__ /* where frames always follow the display */
    SDL_GL_SetSwapInterval(app.options.vsync && !app.options.screenshot ? 1 : 0);
#endif
    return art_init() && feedback_init();
}

int main(int argc, char **argv) {
    int code = options_parse(&app.options, argc, argv);
    if (code >= 0) return code;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        SDL_Log("Cannot start SDL: %s", SDL_GetError());
        return 1;
    }
    app.started = app.running = start() && create_window();
    app.failed = !app.started;
    if (app.started) {
        if (!app.options.screenshot) audio_init();
        audio_volumes(app.front.store.effects, app.front.store.music);
        app.last_counter = app.stats.since = SDL_GetPerformanceCounter();
#ifdef __EMSCRIPTEN__
        web_watch_visibility();
        emscripten_set_main_loop(web_frame, 0, true); /* does not return */
#endif
        while (app.running) frame();
    }
    stop();
#ifdef __EMSCRIPTEN__
    emscripten_force_exit(app.failed);
#endif
    return app.failed;
}
