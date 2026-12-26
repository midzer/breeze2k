/* The screens around the game, and the flow between them. No drawing, devices
 * or files, so tests can walk through it. */
#ifndef BREEZE_FRONT_H
#define BREEZE_FRONT_H

#include "front/store.h"
#include "game/game.h"

typedef enum {
    SCREEN_WELCOME,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_GAME_OVER,
    SCREEN_INITIALS,
} Screen;

/* One press of a menu control. */
typedef enum {
    NAV_NONE,
    NAV_UP,
    NAV_DOWN,
    NAV_LEFT,
    NAV_RIGHT,
    NAV_ACCEPT,
    NAV_BACK,
    NAV_PAUSE,
} Nav;

typedef enum {
    ITEM_START,
    ITEM_WEB,
    ITEM_PLAYER,
    ITEM_DIFFICULTY,
    ITEM_EFFECTS,
    ITEM_MUSIC,
    ITEM_DETAIL,
    ITEM_FULLSCREEN,
    ITEM_QUIT,
    ITEM_RESUME,
    ITEM_RESTART,
    ITEM_EXIT,
} Item;

typedef struct {
    const Item *items;
    int count;
} Menu;

typedef struct {
    Screen screen;
    Store store;
    Game game;
    Game backdrop;  /* behind the menus: the web to start from, turning */
    uint32_t ticks; /* since the screen appeared */
    int cursor;
    int start_level;
    bool ranked;    /* started from the welcome screen, so scores count */
    int melt_ticks; /* the picture melts away before the next screen, if not 0 */
    enum { TO_NOWHERE, TO_GAME, TO_WELCOME, TO_INITIALS } next;

    char initials[INITIALS + 1];
    int letter;
    bool new_score, new_key; /* why initials are asked for */

    bool changed; /* the store needs saving; whoever does so clears this */
    bool quit;
    bool no_quit; /* there is nothing to quit to, as in a browser */
} Front;

void front_init(Front *f); /* the store must be loaded */
/* Skips the welcome screen. Scores do not count. */
void front_practice(Front *f, int level, Difficulty difficulty, bool warp);
void front_nav(Front *f, Nav nav);
void front_letter(Front *f, char letter); /* typed while entering initials */
void front_pause(Front *f);               /* does nothing unless playing */
void front_tick(Front *f, unsigned buttons);

Menu front_menu(const Front *f);  /* of the current screen; empty if it has none */
bool front_plays(const Front *f); /* the game advances with each tick */

#endif
