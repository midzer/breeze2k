#include "platform/web.h"

#include "audio/audio.h"

#include <emscripten.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>

EM_JS_DEPS(web, "$stringToNewUTF8,$UTF8ToString");

/* The Closure compiler renames whatever it does not know, so names shared with
 * the page are quoted. */
/* clang-format off */
EM_JS(char *, storage_read, (void), {
    try {
        const text = window["localStorage"]["getItem"]("breeze2k");
        return text ? stringToNewUTF8(text) : 0;
    } catch (e) {
        return 0;
    }
});

EM_JS(void, storage_write, (const char *text), {
    try {
        window["localStorage"]["setItem"]("breeze2k", UTF8ToString(text));
    } catch (e) {
        console.warn("Settings cannot be kept: " + e);
    }
});

EM_JS(bool, is_fullscreen, (void), { return !!document.fullscreenElement; });

EM_JS(void, set_fullscreen, (bool on), {
    if (!on) {
        document.exitFullscreen?.();
        return;
    }
    const enter = () => document.documentElement.requestFullscreen?.({ navigationUI: "hide" });
    /* Lifting a finger counts as asking for it, but touching the screen does not. */
    enter()?.catch(() => addEventListener("pointerup", () => enter()?.catch(() => {}), { once: true }));
});

EM_JS(void, show_menu_keys, (bool menu), { window["touchControls"]["setMenu"](menu); });

/* Browsers may keep sound off, or stop it, until the player does something. */
EM_JS(void, resume_audio, (void), {
    const audio = Module["SDL2"]?.audioContext;
    if (audio && audio.state !== "running") audio.resume();
});
/* clang-format on */

void web_restore_file(const char *path) {
    char *text = storage_read();
    if (!text) return;
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
    free(text);
}

void web_keep_file(const char *path) {
    char text[4096]; /* store_save writes about 1 KB */
    FILE *f = fopen(path, "r");
    if (!f) return;
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    fclose(f);
    storage_write(text);
}

static bool visibility_changed(int type, const EmscriptenVisibilityChangeEvent *e, void *unused) {
    (void)type;
    (void)unused;
    audio_pause(e->hidden);
    return false;
}

void web_watch_visibility(void) {
    emscripten_set_visibilitychange_callback(NULL, false, visibility_changed);
}

bool web_is_fullscreen(void) { return is_fullscreen(); }
void web_set_fullscreen(bool on) { set_fullscreen(on); }

/* Called by the page when the player lifts a finger or a mouse button. */
EMSCRIPTEN_KEEPALIVE void web_resume_audio(void) { resume_audio(); }

/* Touch keys -------------------------------------------------------------- */

enum { TOUCH_PAUSE = 128, ARROWS = BUTTON_LEFT | BUTTON_RIGHT | BUTTON_UP | BUTTON_DOWN };
enum { REPEAT_DELAY = 400, REPEAT_INTERVAL = 120 }; /* ms */

static struct {
    unsigned held;
    unsigned tapped;  /* pressed since the last tick */
    unsigned pressed; /* not yet seen as navigation */
    unsigned repeating;
    double repeat_at;
    bool plays;
} touch;

/* Called by the page whenever the keys held change. */
EMSCRIPTEN_KEEPALIVE void web_touch(unsigned buttons) {
    touch.pressed |= buttons & ~touch.held;
    touch.tapped |= buttons;
    touch.held = buttons;
}

unsigned web_touch_buttons(void) {
    unsigned buttons = touch.held | touch.tapped;
    touch.tapped = 0;
    return buttons & ~(unsigned)TOUCH_PAUSE;
}

Nav web_touch_nav(bool plays) {
    static const struct {
        uint8_t button, nav;
    } NAVS[] = {
        {TOUCH_PAUSE, NAV_PAUSE}, {BUTTON_UP, NAV_UP},       {BUTTON_DOWN, NAV_DOWN},
        {BUTTON_LEFT, NAV_LEFT},  {BUTTON_RIGHT, NAV_RIGHT}, {BUTTON_FIRE, NAV_ACCEPT},
        {BUTTON_JUMP, NAV_BACK},
    };
    if (plays != touch.plays) {
        touch.plays = plays;
        show_menu_keys(!plays);
    }
    if (plays) touch.pressed &= TOUCH_PAUSE;
    double now = emscripten_get_now();
    touch.repeating &= plays ? 0 : touch.held;
    if (touch.repeating && now >= touch.repeat_at) touch.pressed |= touch.repeating;
    for (size_t i = 0; i < sizeof NAVS / sizeof *NAVS; i++) {
        if (!(touch.pressed & NAVS[i].button)) continue;
        touch.pressed &= ~(unsigned)NAVS[i].button;
        if (NAVS[i].button & ARROWS) {
            bool again = touch.repeating & NAVS[i].button;
            touch.repeating = NAVS[i].button;
            touch.repeat_at = now + (again ? REPEAT_INTERVAL : REPEAT_DELAY);
        }
        return (Nav)NAVS[i].nav;
    }
    touch.pressed = 0;
    return NAV_NONE;
}
