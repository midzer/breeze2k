#include "front/front.h"

#include <string.h>

enum { MELT_TICKS = 64, GAME_OVER_TICKS = 300, GAME_OVER_HOLD = 45 };

static const Item WELCOME[] = {ITEM_START,      ITEM_WEB,        ITEM_PLAYER,
                               ITEM_DIFFICULTY, ITEM_EFFECTS,    ITEM_MUSIC,
                               ITEM_DETAIL,     ITEM_FULLSCREEN, ITEM_QUIT};
static const Item PAUSED[] = {ITEM_RESUME, ITEM_RESTART, ITEM_EFFECTS, ITEM_MUSIC, ITEM_EXIT};

Menu front_menu(const Front *f) {
    if (f->screen == SCREEN_WELCOME) {
        int count = sizeof WELCOME / sizeof *WELCOME;
        return (Menu){WELCOME, f->no_quit ? count - 1 : count}; /* Quit is last */
    }
    if (f->screen == SCREEN_PAUSED) return (Menu){PAUSED, sizeof PAUSED / sizeof *PAUSED};
    return (Menu){NULL, 0};
}

bool front_plays(const Front *f) { return f->screen == SCREEN_PLAYING && !f->melt_ticks; }

static void show(Front *f, Screen screen) {
    f->screen = screen;
    f->ticks = 0;
    f->cursor = 0;
}

static void show_backdrop(Front *f) {
    game_start(&f->backdrop, f->start_level, NORMAL);
    f->backdrop.first_object = -1;
    f->backdrop.web_z = FIXED(Z_WEB + 25);
}

static void show_welcome(Front *f) {
    int last = store_last_start(&f->store);
    if (f->start_level > last) f->start_level = last;
    show(f, SCREEN_WELCOME);
    show_backdrop(f);
}

static void melt(Front *f, int next) {
    f->melt_ticks = MELT_TICKS;
    f->next = next;
}

void front_init(Front *f) {
    f->start_level = f->store.player < 0 ? 0 : store_last_start(&f->store);
    memcpy(f->initials, f->store.player < 0 ? "aaa" : f->store.keys[f->store.player].initials,
           sizeof f->initials);
    show_welcome(f);
}

void front_practice(Front *f, int level, Difficulty difficulty, bool warp) {
    if (warp) game_start_warp(&f->game, level, difficulty);
    else game_start(&f->game, level, difficulty);
    f->ranked = false;
    show(f, SCREEN_PLAYING);
}

/* Menus ----------------------------------------------------------------- */

static int step(int value, int by, int low, int high) {
    value += by;
    return value < low ? low : value > high ? high : value;
}

static void choose_player(Front *f, int by) {
    int player = f->store.player;
    do player += by;
    while (player >= 0 && player < KEYS_KEPT && !f->store.keys[player].initials[0]);
    if (player < -1 || player >= KEYS_KEPT) return;
    f->store.player = player;
    f->start_level = player < 0 ? 0 : store_last_start(&f->store);
    if (player >= 0) memcpy(f->initials, f->store.keys[player].initials, sizeof f->initials);
}

static void adjust(Front *f, Item item, int by) {
    Store *s = &f->store;
    switch (item) {
    case ITEM_WEB: f->start_level = step(f->start_level, by * 2, 0, store_last_start(s)); break;
    case ITEM_PLAYER: choose_player(f, by); break;
    case ITEM_DIFFICULTY:
        s->difficulty = (Difficulty)step((int)s->difficulty, by, EASY, HARD);
        f->start_level = step(f->start_level, 0, 0, store_last_start(s));
        break;
    case ITEM_EFFECTS: s->effects = step(s->effects, by, 0, VOLUME_STEPS); break;
    case ITEM_MUSIC: s->music = step(s->music, by, 0, VOLUME_STEPS); break;
    case ITEM_DETAIL: s->low_detail = !s->low_detail; break;
    case ITEM_FULLSCREEN: s->fullscreen = !s->fullscreen; break;
    default: return;
    }
    f->changed = true;
    if (f->screen == SCREEN_WELCOME && f->start_level != f->backdrop.level) show_backdrop(f);
}

static void accept(Front *f, Item item) {
    switch (item) {
    case ITEM_START:
    case ITEM_RESTART: melt(f, TO_GAME); break;
    case ITEM_EXIT: melt(f, TO_WELCOME); break;
    case ITEM_RESUME: show(f, SCREEN_PLAYING); break;
    case ITEM_QUIT: f->quit = true; break;
    case ITEM_DETAIL:
    case ITEM_FULLSCREEN: adjust(f, item, 1); break;
    default: break;
    }
}

/* Initials --------------------------------------------------------------- */

static const char LETTERS[] = "abcdefghijklmnopqrstuvwxyz0123456789.!- ";

static void turn_letter(Front *f, int by) {
    enum { COUNT = sizeof LETTERS - 1 };
    const char *at = strchr(LETTERS, f->initials[f->letter]);
    int index = at ? (int)(at - LETTERS) : 0;
    f->initials[f->letter] = LETTERS[(index + by + COUNT) % COUNT];
}

static void next_letter(Front *f) {
    if (++f->letter < INITIALS) return;
    f->letter = INITIALS - 1;
    if (f->new_score) store_add_score(&f->store, f->game.score, f->initials);
    if (f->new_key) store_add_key(&f->store, f->game.level, f->initials);
    f->changed = true;
    melt(f, TO_WELCOME);
}

void front_letter(Front *f, char letter) {
    if (f->screen != SCREEN_INITIALS || f->melt_ticks || !letter) return;
    if (letter >= 'A' && letter <= 'Z') letter = (char)(letter - 'A' + 'a');
    if (!strchr(LETTERS, letter)) return;
    f->initials[f->letter] = letter;
    next_letter(f);
}

static void nav_initials(Front *f, Nav nav) {
    switch (nav) {
    case NAV_UP: turn_letter(f, 1); break;
    case NAV_DOWN: turn_letter(f, -1); break;
    case NAV_RIGHT: f->letter = step(f->letter, 1, 0, INITIALS - 1); break;
    case NAV_LEFT:
    case NAV_BACK: f->letter = step(f->letter, -1, 0, INITIALS - 1); break;
    case NAV_ACCEPT: next_letter(f); break;
    default: break;
    }
}

/* Flow --------------------------------------------------------------------- */

/* `gameover`, `dohiscores` */
static void finish_game(Front *f) {
    f->new_score = f->ranked && store_rank(&f->store, f->game.score) >= 0;
    f->new_key = f->ranked && store_earns_key(&f->store, f->game.level);
    f->letter = 0;
    if (!f->new_score && !f->new_key) {
        melt(f, TO_WELCOME);
    } else if (f->store.player >= 0) { /* the Key says who is playing */
        const char *initials = f->store.keys[f->store.player].initials;
        if (f->new_score) store_add_score(&f->store, f->game.score, initials);
        if (f->new_key) store_add_key(&f->store, f->game.level, initials);
        f->changed = true;
        melt(f, TO_WELCOME);
    } else {
        melt(f, TO_INITIALS);
    }
}

void front_pause(Front *f) {
    if (front_plays(f)) show(f, SCREEN_PAUSED);
}

void front_nav(Front *f, Nav nav) {
    if (nav == NAV_NONE || f->melt_ticks) return;
    if (f->screen == SCREEN_PLAYING) {
        if (nav == NAV_BACK || nav == NAV_PAUSE) front_pause(f);
        return;
    }
    if (f->screen == SCREEN_GAME_OVER) {
        if (nav == NAV_ACCEPT && f->ticks > GAME_OVER_HOLD) finish_game(f);
        return;
    }
    if (f->screen == SCREEN_INITIALS) {
        nav_initials(f, nav);
        return;
    }
    Menu menu = front_menu(f);
    Item item = menu.items[f->cursor];
    switch (nav) {
    case NAV_UP: f->cursor = (f->cursor + menu.count - 1) % menu.count; break;
    case NAV_DOWN: f->cursor = (f->cursor + 1) % menu.count; break;
    case NAV_LEFT: adjust(f, item, -1); break;
    case NAV_RIGHT: adjust(f, item, 1); break;
    case NAV_ACCEPT: accept(f, item); break;
    case NAV_PAUSE:
        if (f->screen == SCREEN_PAUSED) show(f, SCREEN_PLAYING);
        else accept(f, ITEM_START);
        break;
    case NAV_BACK:
        if (f->screen == SCREEN_PAUSED) show(f, SCREEN_PLAYING);
        else f->quit = !f->no_quit;
        break;
    default: break;
    }
}

static void change_screen(Front *f) {
    switch (f->next) {
    case TO_GAME:
        /* A practice game keeps its own difficulty when restarted. */
        if (f->screen == SCREEN_WELCOME) f->ranked = true;
        game_start(&f->game, f->ranked ? f->start_level : f->game.level,
                   f->ranked ? f->store.difficulty : f->game.difficulty);
        show(f, SCREEN_PLAYING);
        break;
    case TO_INITIALS: show(f, SCREEN_INITIALS); break;
    case TO_WELCOME:
    case TO_NOWHERE: show_welcome(f); break;
    }
    f->next = TO_NOWHERE;
}

void front_tick(Front *f, unsigned buttons) {
    f->ticks++;
    if (f->melt_ticks) {
        if (!--f->melt_ticks) change_screen(f);
        return;
    }
    f->backdrop.ticks++;
    f->backdrop.star_z = (f->backdrop.star_z + FIXED(1)) & (FIXED(512) - 1);
    /* The web looks around slowly. */
    f->backdrop.web_yaw = (uint8_t)(SINES[f->ticks / 3 & 255] / 24);
    f->backdrop.web_pitch = (uint8_t)(SINES[f->ticks / 5 & 255] / 24);
    if (f->screen == SCREEN_PLAYING) {
        game_tick(&f->game, buttons);
        if (f->game.state == STATE_GAME_OVER || f->game.state == STATE_WON)
            show(f, SCREEN_GAME_OVER);
    } else if (f->screen == SCREEN_GAME_OVER && f->ticks > GAME_OVER_TICKS) {
        finish_game(f);
    }
}
