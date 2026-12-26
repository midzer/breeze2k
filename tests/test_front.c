/* Walks through the menus, and saves and loads scores and Keys. */
#include "front/front.h"
#include "test.h"

#include <stdio.h>
#include <string.h>

static Front front;
static const char PATH[] = "test_store.tmp";

static void begin(void) {
    memset(&front, 0, sizeof front);
    store_defaults(&front.store);
    front_init(&front);
}

static void wait_for(Screen screen) {
    for (int i = 0; i < 1000 && (front.screen != screen || front.melt_ticks); i++)
        front_tick(&front, 0);
    CHECK_EQ(front.screen, screen);
}

/* Starts a game and ends it on the spot. */
static void play(int level, uint32_t score) {
    CHECK_EQ(front.screen, SCREEN_WELCOME);
    front.cursor = 0;
    front_nav(&front, NAV_ACCEPT);
    wait_for(SCREEN_PLAYING);
    front.game.level = level;
    front.game.score = score;
    front.game.state = STATE_GAME_OVER;
    front_tick(&front, 0);
    CHECK_EQ(front.screen, SCREEN_GAME_OVER);
}

static void type(const char *initials) {
    wait_for(SCREEN_INITIALS);
    while (*initials) front_letter(&front, *initials++);
    wait_for(SCREEN_WELCOME);
}

static void scores_and_keys_are_kept(void) {
    begin();
    play(3, 100);
    wait_for(SCREEN_WELCOME); /* nothing earned, nothing asked */
    CHECK_EQ(store_last_start(&front.store), 14);

    play(20, 100); /* web 21 without a high score still earns a Key */
    wait_for(SCREEN_INITIALS);
    CHECK(!front.new_score && front.new_key);
    type("Abc");
    CHECK_EQ(front.store.player, 0);
    CHECK_EQ(store_last_start(&front.store), 18);
    CHECK(!strcmp(front.store.keys[0].initials, "abc"));

    play(40, 450000); /* the Key's owner is known */
    wait_for(SCREEN_WELCOME);
    CHECK_EQ(front.store.scores[NORMAL][1].score, 450000);
    CHECK(!strcmp(front.store.scores[NORMAL][1].initials, "abc"));
    CHECK_EQ(store_last_start(&front.store), 38);
    CHECK_EQ(front.store.scores[HARD][1].score, 400000);
    front.store.difficulty = HARD; /* Keys count per difficulty */
    CHECK_EQ(store_last_start(&front.store), 14);
}

static void lowest_key_makes_room(void) {
    begin();
    static const char *const NAMES[KEYS_KEPT] = {"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
    for (int i = 0; i < KEYS_KEPT; i++) store_add_key(&front.store, 21 + i * 4, NAMES[i]);
    front.store.player = -1;
    CHECK(!store_earns_key(&front.store, 21));
    CHECK(store_earns_key(&front.store, 25));
    store_add_key(&front.store, 25, "new");
    CHECK(!strcmp(front.store.keys[0].initials, "new"));
    CHECK(!strcmp(front.store.keys[1].initials, "bbb"));
}

static void file_round_trip(void) {
    static Store a, b;
    store_defaults(&a);
    a.difficulty = HARD;
    a.music = 3;
    a.fullscreen = true;
    store_add_score(&a, 123456, "a z");
    store_add_key(&a, 30, "q.!");
    CHECK(store_save(&a, PATH));
    CHECK(store_load(&b, PATH));
    CHECK_EQ(b.difficulty, HARD);
    CHECK_EQ(b.music, 3);
    CHECK(b.fullscreen);
    CHECK_EQ(b.player, 0);
    CHECK(!memcmp(a.scores, b.scores, sizeof a.scores));
    CHECK(!memcmp(a.keys, b.keys, sizeof a.keys));

    FILE *f = fopen(PATH, "w");
    fputs("difficulty 77\nplayer 5\nscore 9 abc 5\nscore 1 abcdefghijklmnopqrstuvwxyz 7\n"
          "key \nmusic -4\n\x01\xff\xfe\nscore 0 zzz 42\nkey ab 500 -3 21\n",
          f);
    fclose(f);
    CHECK(store_load(&b, PATH));
    CHECK_EQ(b.difficulty, HARD);
    CHECK_EQ(b.music, 0);
    CHECK_EQ(b.player, -1);
    CHECK_EQ(b.scores[EASY][0].score, 42);
    CHECK_EQ(b.scores[HARD][0].score, 500000);
    CHECK_EQ(b.keys[0].level[EASY], 98);
    CHECK_EQ(b.keys[0].level[HARD], 20);
    remove(PATH);
    CHECK(!store_load(&b, PATH));
    CHECK_EQ(b.scores[NORMAL][0].score, 500000);
}

static void pausing_stops_the_game(void) {
    begin();
    front_nav(&front, NAV_ACCEPT);
    wait_for(SCREEN_PLAYING);
    for (int i = 0; i < 10; i++) front_tick(&front, 0);
    front_nav(&front, NAV_BACK);
    CHECK_EQ(front.screen, SCREEN_PAUSED);
    uint32_t ticks = front.game.ticks;
    for (int i = 0; i < 10; i++) front_tick(&front, 0);
    CHECK_EQ(front.game.ticks, ticks);
    front_nav(&front, NAV_BACK);
    front_tick(&front, 0);
    CHECK_EQ(front.game.ticks, ticks + 1);
    front_pause(&front);
    front_nav(&front, NAV_UP); /* wraps round to "exit" */
    front_nav(&front, NAV_ACCEPT);
    wait_for(SCREEN_WELCOME);
    CHECK(!front.quit);
}

static void practice_does_not_count(void) {
    begin();
    front_practice(&front, 50, HARD, false);
    front.game.score = 900000;
    front.game.state = STATE_GAME_OVER;
    front_tick(&front, 0);
    wait_for(SCREEN_WELCOME);
    CHECK_EQ(front.store.scores[NORMAL][0].score, 500000);
    CHECK(!front.changed);
}

static void browsers_have_no_quit(void) {
    begin();
    int items = front_menu(&front).count;
    front.no_quit = true;
    CHECK_EQ(front_menu(&front).count, items - 1);
    front_nav(&front, NAV_BACK);
    CHECK(!front.quit);
    front_nav(&front, NAV_UP); /* wraps to the last item */
    front_nav(&front, NAV_ACCEPT);
    CHECK(!front.quit);
    front.no_quit = false;
    front_nav(&front, NAV_BACK);
    CHECK(front.quit);
}

static void any_input_is_safe(void) {
    begin();
    uint32_t random = 1;
    for (int i = 0; i < 200000 && !test_failures; i++) {
        random = random * 1664525 + 1013904223u;
        Nav nav = (Nav)(random >> 28);
        if (nav <= NAV_PAUSE) front_nav(&front, nav);
        if (i % 7 == 0) front_letter(&front, (char)(random >> 16));
        if (i % 5000 == 0) front.game.state = STATE_GAME_OVER, front.game.score = random >> 8;
        if (i % 9000 == 0) front.game.level = (int)(random >> 8) % LEVELS;
        front.quit = false;
        front_tick(&front, random >> 20 & 127);
        CHECK(front.cursor >= 0 && front.letter >= 0 && front.letter < INITIALS);
        CHECK(front.start_level >= 0 && front.start_level <= store_last_start(&front.store));
    }
}

int main(void) {
    scores_and_keys_are_kept();
    lowest_key_makes_room();
    file_round_trip();
    pausing_stops_the_game();
    practice_does_not_count();
    browsers_have_no_quit();
    any_input_is_safe();
    return test_failures != 0;
}
