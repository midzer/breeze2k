/* Runs the whole simulation without a window. Other uses:
 *   FIRST LAST [DIFFICULTY]   play these levels, so CTest can spread them
 *   replay FILE HASH          a recorded game must still end the same way
 *   record|warp LEVEL TICKS FILE   record the bot, from a level or bonus zone */
#include "bot.h"
#include "platform/replay.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

enum { LEVEL_LIMIT = 60 * 60 * 15 };

static Game game;
static Difficulty difficulty = NORMAL;

/* Enemy slots an object occupies. */
static int slots_used(const Object *o) {
    switch (o->kind) {
    case KIND_BULLET:
    case KIND_DEAD_BULLET:
    case KIND_SPLASH:
    case KIND_REFLECTED_SHOT:
    case KIND_HORN:
    case KIND_CLAW:
    case KIND_CLAW_REZ:
    case KIND_CLAW_ZOOM1:
    case KIND_CLAW_ZOOM2:
    case KIND_DROID:
    case KIND_REWARD: return 0;
    case KIND_TANKER: return 3;
    default: return 1;
    }
}

static void check_objects(const Game *g) {
    int live = 0, previous = -1, slots = g->enemy_slots;
    for (int i = g->first_object; i >= 0 && live <= MAX_OBJECTS; i = g->objects[i].next) {
        const Object *o = &g->objects[i];
        CHECK_EQ(o->prev, previous);
        CHECK(o->lane >= 0 && o->lane < g->web->lanes);
        slots += slots_used(o);
        previous = i;
        live++;
    }
    CHECK(live <= MAX_OBJECTS);
    CHECK_EQ(slots, 32);
    for (int i = 0; i < MAX_BULLETS; i++)
        if (g->bullets[i] >= 0) CHECK_EQ(g->objects[g->bullets[i]].kind, KIND_BULLET);
    for (int i = 0; i < g->web->lanes; i++)
        if (g->spikes[i] >= 0) CHECK_EQ(g->objects[g->spikes[i]].kind, KIND_SPIKE);
    CHECK(g->enemy_shots >= -1 && g->enemy_shots <= 4);
    CHECK(g->player_shots >= -1 && g->player_shots <= 7);
    CHECK(g->droid_shots >= -1 && g->droid_shots <= 7);
}

static uint32_t hash_game(const Game *g, uint32_t hash) {
    for (int i = g->first_object; i >= 0; i = g->objects[i].next) {
        const Object *o = &g->objects[i];
        hash = (hash ^ o->kind) * 16777619u;
        hash = (hash ^ (uint32_t)o->z) * 16777619u;
        hash = (hash ^ (uint32_t)o->x) * 16777619u;
    }
    return (hash ^ g->score) * 16777619u;
}

/* The bot clears the level with unlimited lives. */
static void levels_can_be_finished(int first, int last) {
    int deaths = 0, slowest = 0;
    for (int level = first - 1; level < last && !test_failures; level++) {
        game_start(&game, level, difficulty);
        int tick = 0;
        Bot bot = {0, 0};
        while (game.level == level && game.state != STATE_WON && tick < LEVEL_LIMIT &&
               !test_failures) {
            if (game.lives < 3) deaths++, game.lives = 3;
            game_tick(&game, bot_careful(&bot, &game));
            check_objects(&game);
            tick++;
        }
        if (tick >= LEVEL_LIMIT)
            fprintf(stderr, "level %d: state %d wave %d left %d slots %d\n", level + 1, game.state,
                    game.wave, game.enemies_left, game.enemy_slots);
        CHECK(tick < LEVEL_LIMIT);
        if (tick > slowest) slowest = tick;
        if (test_failures) fprintf(stderr, "failed in level %d at tick %d\n", level + 1, tick);
    }
    printf("%d deaths, slowest level %d s\n", deaths, slowest / 60);
}

static void equal_input_gives_equal_results(void) {
    uint32_t hashes[2];
    for (int run = 0; run < 2; run++) {
        hashes[run] = 2166136261u;
        memset(&game, run ? 0xff : 0, sizeof game); /* leftovers must not matter */
        game_start(&game, 20, difficulty);
        for (int i = 0; i < 20000; i++) {
            game_tick(&game, bot_buttons(&game));
            hashes[run] = hash_game(&game, hashes[run]);
        }
    }
    CHECK_EQ(hashes[0], hashes[1]);
}

static void idle_player_loses(void) {
    game_start(&game, 0, difficulty);
    int ticks = 0;
    while (game.state != STATE_GAME_OVER && ++ticks < LEVEL_LIMIT) game_tick(&game, 0);
    CHECK_EQ(game.state, STATE_GAME_OVER);
}

/* Flying down the web, the claw steers and fires but cannot start a jump. */
static void claw_obeys_while_leaving(void) {
    static const unsigned STEER[] = {BUTTON_LEFT, BUTTON_RIGHT};
    for (int i = 0; i < 2; i++) {
        game_start(&game, 0, difficulty);
        while (game.state != STATE_PLAY) game_tick(&game, 0);
        game.jump_enabled = true;
        game_begin_exit(&game);
        const Object *claw = &game.objects[game.claw];
        int lane = claw->lane, shots = game.player_shots;
        bool fired = false, moved = false;
        while (claw->kind == KIND_CLAW_ZOOM1) {
            game_tick(&game, STEER[i] | BUTTON_FIRE | BUTTON_JUMP);
            CHECK_EQ(game.jump_speed, 0);
            fired |= game.player_shots < shots;
            moved |= claw->lane != lane; /* may come full circle */
        }
        CHECK_EQ(claw->kind, KIND_CLAW_ZOOM2);
        CHECK(moved);
        CHECK(fired);
    }
}

static void scores_follow_the_table(void) {
    static const unsigned EXPECTED[][2] = {{4, 250}, {5, 500}, {6, 750}, {12, 2000}, {13, 5000}};
    for (int i = 0; i < 5; i++) {
        game_start(&game, 0, difficulty);
        game_score(&game, (int)EXPECTED[i][0]);
        CHECK_EQ(game.score, EXPECTED[i][1]);
    }
}

/* The last web ends the game; every enemy and effect turns up on the way. */
static void last_levels_lead_to_victory(void) {
    unsigned seen = 0;
    Bot bot = {0, 0};
    game_start(&game, LEVELS - 40, difficulty);
    for (int tick = 0; tick < LEVEL_LIMIT * 4 && game.state != STATE_WON; tick++) {
        game.lives = 3;
        if (game.level == LEVELS - 36) game.level = LEVELS - 4;
        game_tick(&game, bot_careful(&bot, &game));
        for (int i = game.first_object; i >= 0; i = game.objects[i].next)
            seen |= 1u << game.objects[i].kind;
    }
    CHECK_EQ(game.state, STATE_WON);
    CHECK_EQ(game.level, LEVELS - 1);
    CHECK_EQ(seen >> 1, (1u << KIND_REWARD) - 1);
}

/* Saves a game of the bot's, for regression tests, screenshots and profiling. */
static bool record(bool warp, int level, int ticks, const char *path) {
    Recorder recorder;
    Bot bot = {0, 0};
    if (!recorder_open(&recorder, path, level - 1, difficulty, warp)) return false;
    if (warp) game_start_warp(&game, level - 1, difficulty);
    else game_start(&game, level - 1, difficulty);
    while (ticks-- && game.state != STATE_GAME_OVER) {
        unsigned buttons = bot_careful(&bot, &game);
        recorder_add(&recorder, buttons);
        game_tick(&game, buttons);
    }
    return recorder_close(&recorder);
}

static void replays_repeat_the_input(void) {
    static const char PATH[] = "test_replay.tmp";
    Recorder recorder;
    Replay replay;
    unsigned buttons = 0;
    CHECK(recorder_open(&recorder, PATH, 6, HARD, true));
    for (int i = 0; i < 1000; i++) recorder_add(&recorder, i < 600 ? BUTTON_FIRE : i & 3);
    CHECK(recorder_close(&recorder));
    CHECK(replay_load(&replay, PATH));
    CHECK_EQ(replay.level, 6);
    CHECK_EQ(replay.difficulty, HARD);
    CHECK(replay.warp);
    for (int i = 0; i < 1000; i++) {
        CHECK(replay_next(&replay, &buttons));
        CHECK_EQ(buttons, i < 600 ? BUTTON_FIRE : i & 3);
    }
    CHECK(!replay_next(&replay, &buttons));
    replay_free(&replay);
    remove(PATH);
}

static uint32_t hash_warp(const Warp *w, uint32_t hash) {
    hash = (hash ^ w->phase) * 16777619u;
    hash = (hash ^ (uint32_t)w->x.position) * 16777619u;
    hash = (hash ^ (uint32_t)w->y.position) * 16777619u;
    hash = (hash ^ (uint32_t)w->roll.position) * 16777619u;
    return (hash ^ (uint32_t)w->distance) * 16777619u;
}

/* Any change to the rules shows here. After an intended one, update the hash
 * in CMakeLists.txt, or record the game again if it no longer makes sense. */
static void recorded_game_ends_the_same(const char *path, const char *expected) {
    Replay replay;
    unsigned buttons;
    uint32_t hash = 2166136261u;
    CHECK(replay_load(&replay, path));
    if (test_failures) return;
    Difficulty played = (Difficulty)replay.difficulty;
    if (replay.warp) game_start_warp(&game, replay.level, played);
    else game_start(&game, replay.level, played);
    while (replay_next(&replay, &buttons)) {
        game_tick(&game, buttons);
        hash = hash_game(&game, hash);
        hash = (hash ^ (uint32_t)game.state) * 16777619u;
        if (game.state == STATE_WARP) hash = hash_warp(&game.warp, hash);
    }
    replay_free(&replay);
    printf("level %d, score %u, hash %08x\n", game.level + 1, (unsigned)game.score, (unsigned)hash);
    CHECK_EQ(hash, strtoul(expected, NULL, 16));
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "replay")) {
        recorded_game_ends_the_same(argv[2], argv[3]);
        return test_failures != 0;
    }
    if (argc == 5) return !record(!strcmp(argv[1], "warp"), atoi(argv[2]), atoi(argv[3]), argv[4]);
    if (argc == 4) difficulty = (Difficulty)atoi(argv[3]);
    if (argc >= 3) {
        levels_can_be_finished(atoi(argv[1]), atoi(argv[2]));
        return test_failures != 0;
    }
    scores_follow_the_table();
    replays_repeat_the_input();
    idle_player_loses();
    claw_obeys_while_leaving();
    equal_input_gives_equal_results();
    last_levels_lead_to_victory();
    return test_failures != 0;
}
