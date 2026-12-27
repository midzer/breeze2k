/* Level setup, the per-tick state machine, camera, waves and scoring. */
#include "game/game.h"

#include <string.h>

enum {
    ENEMY_SLOTS = 32,
    ENEMY_RESERVE = 21, /* leaves room for eleven new enemies at once */
    SHOTS = 7,          /* counts down through zero: eight in flight */
    GLOW = 248,
    EXTRA_LIFE_EVERY = 20000,
    PULSE_PHASES = 16,
};

int game_random(Game *g) { return RANDOM_TABLE[++g->random & 255]; }
int game_random_below(Game *g, int limit) { return game_random(g) * limit >> 8; }

void game_sound(Game *g, int id, int priority, int pitch) {
    if (g->sound_count == MAX_SOUNDS) return;
    g->sounds[g->sound_count++] = (Sound){(uint8_t)id, (int16_t)priority, (int16_t)pitch};
}

void game_message(Game *g, MessageId id) { g->message = (Message){id, 100, 50, FIXED(1)}; }

static void message_tick(Message *m) {
    if (!m->id) return;
    if (m->hold >= 0) {
        m->hold--;
        return;
    }
    m->height += FIXED(0.5);
    if (--m->stretch < 0) m->id = MESSAGE_NONE;
}

static void extra_life(Game *g) {
    g->lives++;
    g->rainbow_ticks = 50;
    game_sound(g, 24, 3, 0);
    effect_reward(g, LOOK_ONE_UP);
}

void game_score(Game *g, int entry) {
    uint32_t points = SCORES[entry * 2 + 1] + 1u;
    for (int digit = SCORES[entry * 2]; digit < 7; digit++) points *= 10;
    uint32_t before = g->score / EXTRA_LIFE_EVERY;
    g->score += points;
    for (uint32_t n = g->score / EXTRA_LIFE_EVERY; n > before; n--) extra_life(g);
}

/* Levels --------------------------------------------------------------- */

static int at_most(int value, int limit) { return value < limit ? value : limit; }

/* `sweb`, `rsetw`: a fresh web and wave. Upgrades do not carry over. */
static void level_load(Game *g) {
    int level = g->level;
    g->web = &WEBS[WEB_ORDER[16 + (level & 31)]];
    g->web_hue = WEB_HUES[level >> 4];

    objects_clear(g);
    g->enemy_slots = ENEMY_SLOTS;
    int harder = (int)g->difficulty - NORMAL;
    g->enemy_reserve = ENEMY_RESERVE - 2 * harder;
    g->player_shots = g->droid_shots = SHOTS;
    g->enemy_shots = at_most(level >> 3, 3) + harder;
    if (g->enemy_shots < 0) g->enemy_shots = 0;
    g->spiker_slots = 0;
    g->bullet_slots = 8;

    const Wave *wave = &WAVES[level];
    g->spawn_count = wave->spawn_count;
    for (int i = 0; i < wave->spawn_count; i++) {
        g->spawns[i].interval = wave->spawns[i].interval;
        g->spawns[i].timer = wave->spawns[i].interval / 2;
        g->spawns[i].kind = wave->spawns[i].kind;
    }
    g->enemies_left = wave->duration;
    g->wave = WAVE_RUNNING;

    g->flipper_speed = FLIPPER_SPEEDS[level >> 1];
    g->tanker_speed = TANKER_SPEEDS[level >> 1];
    g->spiker_speed = SPIKER_SPEEDS[level >> 1];
    g->fuseball_speed = FUSEBALL_SPEEDS[level >> 1];
    /* `rsetw` looks each value up with the previous result, from fixed level 16. */
    g->flip_rate = FLIP_SPEEDS[1];
    g->fuse_cross_delay = CROSS_DELAYS[g->flip_rate];
    g->flip_pause = FLIP_PAUSES[g->fuse_cross_delay];
    g->super_chance = at_most(level, 63) * 4;
    g->spiral_chance = at_most(level, 127) * 2;
    g->wave_super_chance = level < 16 ? 0 : at_most(level - 16, 127) * 2;
    g->pulse_timer = g->pulse_reload = PULSAR_DELAYS[level >> 2] & 255;
    g->pulse_phase = 0;
    g->pulse_sounded = false;

    g->zaps_left = 1;
    zapper_stop(g);
    g->kills_to_powerup = 0;
    g->powerup_interval = POWERUP_DELAYS[level >> 2] & 255;
    g->powerups_taken = 0;
    g->laser = g->jump_enabled = false;
    g->shot_speed = FIXED(3.5);
    if (g->early_droid < 0) g->early_droid = 0;
}

/* `it`: every life starts with the web flying in. */
static void life_start(Game *g) {
    level_load(g);
    claw_add(g);
    g->view_x = g->view_y = g->view_z = 0;
    g->view_x_target = g->view_y_target = 0;
    g->web_z = FIXED(Z_WEB + 256);
    g->web_pitch = 0;
    g->web_yaw = 0;
    g->web_visible = true;
    g->star_streaks = 0;
    g->star_streak_gap = 0;
    g->engine = ENGINE_OFF;
    g->state = STATE_WEB_ARRIVES;
}

void game_start(Game *g, int level, Difficulty difficulty) {
    memset(g, 0, sizeof *g);
    g->difficulty = difficulty;
    g->level = level;
    g->lives = 3;
    g->warp_tokens_needed = 2;
    g->enemy_fire_timer = 112;
    life_start(g);
}

static void enter_warp(Game *g) {
    g->message.id = MESSAGE_NONE;
    warp_start(g);
    g->state = STATE_WARP;
}

void game_start_warp(Game *g, int level, Difficulty difficulty) {
    game_start(g, level, difficulty);
    /* As if it had just left a web at full speed. */
    g->web_z = FIXED(Z_WEB);
    g->zoom_speed = FIXED(5);
    g->zoom_distance = FIXED(800);
    g->view_z = -g->zoom_distance;
    enter_warp(g);
}

static void lose_life(Game *g) {
    g->lives--;
    g->message.id = MESSAGE_NONE;
    if (g->lives < 0) g->state = STATE_GAME_OVER;
    else life_start(g);
}

/* `szoom` */
void game_begin_exit(Game *g) {
    g->wave = WAVE_LEAVING;
    if (g->early_droid < 0) g->early_droid = 0;
    if (!g->skipping) zapper_stop(g);
    g->state = STATE_ZOOM_WEB;
    g->web_glow_target = 0;
    g->objects[g->claw].kind = KIND_CLAW_ZOOM1;
    g->zoom_speed = g->zoom_distance = 0;
    g->engine = ENGINE_ZOOM;
    g->engine_pitch = 10;
    if (g->level >= 3 && g->level <= 15 && !g->skipping) {
        game_message(g, MESSAGE_AVOID_SPIKES);
        g->message.hold = 250;
    }
}

static void begin_next_web(Game *g) {
    level_load(g);
    game_message(g, MESSAGE_RECHARGE);
    g->message.hold = 250;
    g->flash = 15;
    g->state = STATE_NEXT_WEB;
}

/* `zoo2off`, `sweb0` */
static void enter_next_level(Game *g) {
    g->view_z -= 2 * g->zoom_distance;
    g->view_x = g->view_y = g->view_x_target = g->view_y_target = 0;
    g->star_streak_gap = -g->star_streak_gap;
    g->flash = 15;
    g->engine = ENGINE_OFF;
    game_sound(g, 9, 400, 0);
    g->warp_sound_delay = 80;
    g->skipping = false;
    g->web_visible = true;
    if (g->level + 1 >= LEVELS) {
        g->state = STATE_WON;
        return;
    }
    g->level++;
    if (g->warp_tokens_needed < 0) {
        g->warp_tokens_needed = 2;
        enter_warp(g);
    } else {
        begin_next_web(g);
    }
}

void game_capture(Game *g, Object *captor) {
    if (g->wave == WAVE_LEAVING) return;
    g->captor = object_index(g, captor);
    g->state = STATE_CAPTURED;
    g->engine = ENGINE_CAPTURE; /* a scream of falling pitch */
    g->engine_pitch = 0;
    game_message(g, MESSAGE_CAUGHT);
}

void game_pull_back(Game *g) {
    g->state = STATE_PULL_BACK;
    g->web_glow_target = 0;
}

/* Playing -------------------------------------------------------------- */

/* `newgen` */
static void wave_tick(Game *g) {
    if (g->wave != WAVE_RUNNING) return;
    for (int i = 0; i < g->spawn_count; i++) {
        if (--g->spawns[i].timer >= 0) continue;
        if (g->enemy_slots <= g->enemy_reserve) continue; /* keeps trying */
        g->spawns[i].timer = g->spawns[i].interval;
        enemy_spawn(g, g->spawns[i].kind);
        if (--g->enemies_left < 0) g->wave = WAVE_SPAWNED;
    }
}

static void approach(Game *g, Object *o) {
    o->z -= FIXED(2);
    if (whole(o->z) > Z_BACK) return;
    if (o->kind == KIND_PULSAR && g->pulse_phase < 3) o->z += FIXED(2);
    else o->approaching = false;
}

static bool is_enemy(const Object *o) {
    switch (o->kind) {
    case KIND_FLIPPER:
    case KIND_TANKER:
    case KIND_SPIKE:
    case KIND_SPIKER:
    case KIND_ENEMY_SHOT:
    case KIND_FUSEBALL:
    case KIND_PULSAR:
    case KIND_SPARK:
    case KIND_MIRROR:
    case KIND_REFLECTED_SHOT:
    case KIND_HORN:
    case KIND_ADROID: return true;
    default: return false;
    }
}

/* Runs on enemy time: not at all, once or twice in a tick. */
static void enemy_object_tick(Game *g, Object *o) {
    int kind = o->kind;
    for (int i = 0; i < g->enemy_steps && !o->removal && !o->exploding && o->kind == kind; i++) {
        Fixed z = o->z;
        if (o->approaching) approach(g, o);
        else if (kind == KIND_ENEMY_SHOT || kind == KIND_REFLECTED_SHOT || kind == KIND_HORN)
            enemy_shot_tick(g, o);
        else enemy_tick(g, o);
        o->last_step = o->z - z;
    }
}

static void object_tick(Game *g, Object *o, unsigned buttons) {
    switch (o->kind) {
    case KIND_IDLE: break;
    case KIND_BULLET:
    case KIND_DEAD_BULLET:
    case KIND_SPLASH: bullet_tick(g, o); break;
    case KIND_CLAW: claw_tick(g, o, buttons); break;
    case KIND_CLAW_REZ: claw_rez_tick(g, o, buttons); break;
    case KIND_CLAW_ZOOM1: claw_zoom1_tick(g, o, buttons); break;
    case KIND_CLAW_ZOOM2: claw_zoom2_tick(g, o); break;
    case KIND_DROID: droid_tick(g, o); break;
    case KIND_POWERUP: powerup_tick(g, o); break;
    case KIND_RING:
    case KIND_SPHERE:
    case KIND_BONUS:
    case KIND_REWARD: effect_tick(g, o); break;
    }
}

/* `run_objects` */
static void objects_tick(Game *g, unsigned buttons) {
    for (int i = 0; i < g->enemy_steps; i++) {
        if (--g->pulse_timer >= 0) continue;
        g->pulse_timer = g->pulse_reload;
        g->pulse_phase = (g->pulse_phase + 1) % PULSE_PHASES;
        if (!g->pulse_phase) g->pulse_sounded = false;
    }
    g->zap_tick = g->zapping && !(g->ticks & 3) && g->enemy_steps ? ZAP_READY : ZAP_IDLE;

    int nearest = 500, nearest_lane = 0, farthest = 0;
    for (int i = g->first_object, next; i >= 0; i = next) {
        Object *o = &g->objects[i];
        next = o->next;
        bool enemy = is_enemy(o);
        if (enemy && o->approaching) enemy_object_tick(g, o);
        int z = whole(o->z);
        if (o->threat > 0) {
            if (z <= nearest) nearest = z, nearest_lane = o->lane;
            if (z > farthest) farthest = z;
        }
        if (o->approaching || o->removal) continue;
        if (enemy) enemy_object_tick(g, o);
        else object_tick(g, o, buttons);
    }
    g->nearest_enemy_lane = nearest_lane;

    /* The level is over once nothing is left below the rim. */
    if (g->wave == WAVE_SPAWNED && farthest <= Z_RIM && g->state == STATE_PLAY) {
        game_begin_exit(g);
    } else if (g->wave != WAVE_LEAVING) {
        bool nothing_left = g->zap_tick == ZAP_READY;
        bool desperate = g->zap_tick == ZAP_HIT && g->zaps_left < 0;
        if (nothing_left || desperate) zapper_stop(g);
    }
    objects_settle(g);
}

static Fixed move_to(Fixed from, Fixed to, Fixed step) {
    if (from < to) return from + step;
    return from > to ? from - step : from;
}

/* `vp_xform` */
static void camera_tick(Game *g) {
    Fixed step = g->jump_speed ? FIXED(0.5) : FIXED(0.25);
    g->view_x = move_to(g->view_x, g->view_x_target, step);
    g->view_y = move_to(g->view_y, g->view_y_target, step);
    g->view_z = move_to(g->view_z & ~0x7fff, 0, FIXED(0.5));
}

/* `vp_set`: the camera leans halfway towards the claw. */
static void camera_follow(Game *g) {
    const Object *claw = &g->objects[g->claw];
    g->view_x_target = FIXED(whole(claw->x) >> 1);
    g->view_y_target = FIXED(whole(claw->y) >> 1);
}

static void play_tick(Game *g, unsigned buttons) {
    if (buttons & BUTTON_ZAP) zapper_fire(g);
    objects_tick(g, buttons);
    camera_follow(g);
}

static void settle_web(Game *g) {
    g->web_glow_target = GLOW;
    g->state = STATE_PLAY;
}

static void web_arrives_tick(Game *g) {
    g->web_z -= FIXED(1);
    g->web_pitch++;
    g->web_yaw = (uint8_t)((g->web_pitch >> 1) + 128);
    if (g->web_pitch) return;
    g->web_yaw = 0;
    settle_web(g);
}

static void zoom_web_tick(Game *g, unsigned buttons) {
    g->star_streaks = 3;
    g->star_streak_gap += 0x4000;
    g->view_z += g->zoom_speed;
    g->zoom_distance += g->zoom_speed;
    g->zoom_speed += 0x400;
    if (whole(g->view_z) > 260) {
        g->state = STATE_ZOOM_SPACE;
        g->web_visible = false;
    } else {
        play_tick(g, buttons);
    }
}

static void zoom_space_tick(Game *g) {
    objects_tick(g, 0);
    Object *claw = &g->objects[g->claw];
    bool arrived = whole(claw->z) >= 2000;
    g->star_streak_gap += 0x4000;
    g->view_z += g->zoom_speed;
    g->zoom_distance += g->zoom_speed;
    g->zoom_speed += 0x400;
    claw->depth_gap -= 0x40;
    g->claw_dash += 0x1000;
    if (arrived) enter_next_level(g);
}

static void next_web_tick(Game *g) {
    g->star_streak_gap += 0x4000;
    if (g->warp_sound_delay && !--g->warp_sound_delay) game_sound(g, 22, 101, 0);
    g->zoom_speed -= 0x400;
    g->view_z += g->zoom_speed;
    g->zoom_distance -= g->zoom_speed;
    if (g->zoom_distance > 0) return;
    g->zoom_speed = g->zoom_distance = 0;
    g->star_streaks = 0;
    g->star_streak_gap = 0;
    claw_add(g);
    settle_web(g);
}

static void captured_tick(Game *g) {
    Object *claw = &g->objects[g->claw];
    g->engine_pitch--;
    g->objects[g->captor].z += FIXED(2);
    claw->z += FIXED(2);
    if (whole(claw->z) >= Z_BACK) game_pull_back(g);
}

static void pull_back_tick(Game *g) {
    g->view_z -= FIXED(8);
    if (whole(g->view_z) > -400) return;
    g->engine = ENGINE_OFF;
    lose_life(g);
}

static void zapped_tick(Game *g) {
    Object *claw = &g->objects[g->claw];
    g->view_x_target = claw->x & ~0x3fff;
    g->view_y_target = claw->y & ~0x3fff;
    claw->roll += 12;
    claw->depth_gap -= 0x80;
    g->view_z -= 0x11000;
    claw->z -= FIXED(0.25);
    if (claw->z >= 0) {
        camera_tick(g);
        return;
    }
    claw->look = LOOK_NONE;
    game_pull_back(g);
}

void game_tick(Game *g, unsigned buttons) {
    g->sound_count = 0;
    g->ticks++;
    g->star_z = (g->star_z + FIXED(2)) & (FIXED(512) - 1);
    g->enemy_part += 4 + (int)g->difficulty;
    g->enemy_steps = g->enemy_part / 5;
    g->enemy_part %= 5;
    message_tick(&g->message);
    if (g->web_glow != g->web_glow_target) g->web_glow += g->web_glow_target ? 8 : -8;
    if (g->rainbow_ticks) g->rainbow_ticks--;
    if (g->flash) g->flash--;

    switch (g->state) {
    case STATE_WEB_ARRIVES: web_arrives_tick(g); break;
    case STATE_PLAY:
        camera_tick(g);
        for (int i = 0; i < g->enemy_steps; i++) wave_tick(g);
        play_tick(g, buttons);
        break;
    case STATE_ZOOM_WEB: zoom_web_tick(g, buttons); break;
    case STATE_ZOOM_SPACE: zoom_space_tick(g); break;
    case STATE_WARP:
        if (!warp_tick(g, buttons)) begin_next_web(g);
        break;
    case STATE_NEXT_WEB: next_web_tick(g); break;
    case STATE_CAPTURED: captured_tick(g); break;
    case STATE_PULL_BACK: pull_back_tick(g); break;
    case STATE_ZAPPED: zapped_tick(g); break;
    case STATE_GAME_OVER:
    case STATE_WON: break;
    }
}
