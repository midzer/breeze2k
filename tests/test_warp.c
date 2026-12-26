/* Flies the bonus zones with a scripted pilot. With arguments ZONE
 * [DIFFICULTY], flies every course of that zone, so CTest can spread them over the processors. */
#include "bot.h"
#include "test.h"

#include <stdlib.h>

static Game game;
static Difficulty difficulty = NORMAL;

/* Leaves a web with every warp token collected. */
static void enter_zone(int level, int flown) {
    game_start(&game, level - 1, difficulty);
    for (int i = 0; i < ZONE_COUNT; i++) game.zones_flown[i] = flown;
    game.warp_tokens_needed = -1;
    while (game.state != STATE_PLAY) game_tick(&game, 0);
    game_begin_exit(&game);
    while (game.state != STATE_WARP && game.level < level) game_tick(&game, 0);
    CHECK_EQ(game.state, STATE_WARP);
    CHECK_EQ(game.warp_tokens_needed, 2);
}

static int fly(bool pilot) {
    int ticks = 0;
    while (game.state == STATE_WARP && ++ticks < 60 * 60 * 5) {
        game_tick(&game, pilot ? bot_warp(&game) : 0);
        CHECK(game.warp.gate_count < MAX_GATES);
    }
    CHECK_EQ(game.state, STATE_NEXT_WEB);
    return ticks;
}

static void every_course_can_be_won(int zone) {
    static const int LEVEL[ZONE_COUNT] = {[ZONE_GATES] = 5, [ZONE_TUNNEL] = 20, [ZONE_RINGS] = 40};
    for (int flown = 0; flown < 8 * (zone == ZONE_TUNNEL ? 4 : 2); flown++) {
        enter_zone(LEVEL[zone], flown);
        CHECK_EQ(game.warp.zone, zone);
        uint32_t score = game.score;
        int ticks = fly(true);
        printf("course %d: %d s, %u points\n", flown, ticks / 60, (unsigned)(game.score - score));
        CHECK_EQ(game.level, LEVEL[zone] + 4);
        CHECK(game.score > score);
    }
}

static void idle_pilot_goes_on_to_the_next_web(void) {
    static const int LEVEL[] = {5, 20, 40, 60};
    for (int i = 0; i < 4; i++) {
        enter_zone(LEVEL[i], 0);
        fly(false);
        CHECK_EQ(game.level, LEVEL[i]);
        while (game.state == STATE_NEXT_WEB) game_tick(&game, 0);
        CHECK_EQ(game.state, STATE_PLAY);
        CHECK_EQ(game.view_z, 0);
    }
}

static void last_webs_are_not_skipped(void) {
    enter_zone(89, 0); /* counting from 0, level 89 is the last to warp */
    fly(true);
    CHECK_EQ(game.level, 93);
    enter_zone(90, 0);
    fly(true);
    CHECK_EQ(game.level, 90);
}

int main(int argc, char **argv) {
    if (argc == 3) difficulty = (Difficulty)atoi(argv[2]);
    if (argc >= 2) {
        every_course_can_be_won(atoi(argv[1]));
        return test_failures != 0;
    }
    idle_pilot_goes_on_to_the_next_web();
    last_webs_are_not_skipped();
    return test_failures != 0;
}
