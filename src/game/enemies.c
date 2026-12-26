/* Enemy behaviour. Each section names the original routines it follows. */
#include "game/game.h"

#include <stdlib.h>

void enemy_kill(Game *g, Object *o) {
    game_sound(g, 16, 2, game_random(g) + 128);
    o->hue = (uint8_t)((game_random(g) & 15) << 4);
    o->timer2 = 0; /* a ring rather than a sphere */
    o->kind = KIND_IDLE;
    o->look = LOOK_NONE;
    o->exploding = true;
}

static void kill_for(Game *g, Object *o, int score_entry) {
    game_score(g, score_entry);
    enemy_kill(g, o);
}

static void fry_claw(Game *g) {
    game_message(g, MESSAGE_FRIED);
    claw_zap(g);
}

/* A new enemy at the back of a random lane, seen first as a distant dot. */
static Object *arrive(Game *g, Kind kind, Look look, int lane) {
    Object *o = object_add(g);
    if (!o) return NULL;
    o->kind = (uint8_t)kind;
    o->look = (uint8_t)look;
    o->threat = 1;
    o->lane = (int16_t)lane;
    o->z = FIXED(Z_BACK + 300);
    o->approaching = true;
    web_place(g, o);
    return o;
}

/* `alienfire`: climbing enemies share one timer. */
static void fire_at_claw(Game *g, const Object *from) {
    if (--g->enemy_fire_timer >= 0) return;
    g->enemy_fire_timer = 112;
    if (g->wave == WAVE_LEAVING || g->enemy_shots < 0 || whole(from->z) <= Z_WEB - 20) return;
    Object *o = object_add(g);
    if (!o) return;
    g->enemy_shots--;
    g->enemy_slots--;
    o->kind = KIND_ENEMY_SHOT;
    o->look = LOOK_ENEMY_SHOT;
    o->threat = 1;
    o->x = from->x;
    o->y = from->y;
    o->z = from->z;
    o->lane = from->lane;
    o->hue = 0x48;
}

static void shot_hits_claw(Game *g, Object *o) {
    if (g->wave == WAVE_LEAVING) return;
    game_message(g, MESSAGE_SHOT);
    claw_zap(g);
    if (o->kind != KIND_ENEMY_SHOT) { /* one of the player's own, sent back */
        o->removal = FREE_BULLET;
        return;
    }
    g->enemy_shots++;
    enemy_kill(g, o);
}

/* `run_ashot`, `refsht`, `refsht2` */
void enemy_shot_tick(Game *g, Object *o) {
    if (o->kind == KIND_ENEMY_SHOT) {
        o->roll += 4;
        o->hue += 0x30;
        o->z -= FIXED(1.5);
        if (shot_hits(g, o)) {
            g->enemy_shots++;
            enemy_kill(g, o);
        } else if (whole(o->z) <= Z_RIM) {
            o->removal = FREE_ENEMY_SHOT;
        } else if (claw_touched_by(g, o, o->lane)) {
            shot_hits_claw(g, o);
        }
        return;
    }
    if (o->kind == KIND_HORN) {
        o->roll += 4;
        shot_hits(g, o); /* sweeps up the player's shots */
        o->z -= g->shot_speed / 2;
    } else {
        o->z -= g->shot_speed;
    }
    if (claw_touched_by(g, o, o->lane)) shot_hits_claw(g, o);
    else if (whole(o->z) < 1) o->removal = FREE_BULLET;
}

/* Flippers and Beasts -------------------------------------------------- */

/* `flip_set_left`, `flip_set_right`: turn about the edge shared with the
 * neighbouring lane. Open webs turn back at their ends. */
static void start_flip(Game *g, Object *o, int direction) {
    int next = web_neighbour(g, o->lane, direction);
    if (next < 0) {
        direction = -direction;
        next = web_neighbour(g, o->lane, direction);
    }
    Lane l = web_lane(g, o->lane);
    o->x = FIXED(direction < 0 ? l.x0 : l.x1);
    o->y = FIXED(direction < 0 ? l.y0 : l.y1);
    o->lane = (int16_t)next;
    o->flip_target = g->web->angles[next];
    o->pivot = (int8_t)(direction < 0 ? 9 : -9);
    int rate = g->flip_rate * (o->breed == BREED_SUPER ? 2 : 1);
    o->flip_step = (int8_t)(direction * rate);
    o->mode = FLIPPER_FLIP;
}

/* `flip_set` */
static void flip_towards_claw(Game *g, Object *o) {
    int target = g->objects[g->claw].lane;
    o->from_lane = o->lane;
    if (o->lane == target) {
        o->mode = FLIPPER_WAIT;
        o->pivot = 0;
        return;
    }
    int direction = web_direction(g, o->lane, target);
    start_flip(g, o, o->breed == BREED_SPIRAL ? -direction : direction);
}

static void flipper_climb(Game *g, Object *o) {
    if (o->breed == BREED_BEAST) {
        Object *bullet = bullet_touching(g, o);
        if (bullet) {
            if (!o->armour) {
                kill_for(g, o, 0);
                return;
            }
            /* Each hit breaks off a horn, which carries on towards the player. */
            bullet->look = o->armour == 2 ? LOOK_HORN2 : LOOK_HORN3;
            bullet->kind = KIND_HORN;
            bullet_remove_from_slot(g, bullet);
            o->armour--;
            return;
        }
    } else if (shot_hits(g, o)) {
        kill_for(g, o, 0);
        return;
    }
    fire_at_claw(g, o);
    o->z -= g->flipper_speed;
    if (whole(o->z) <= Z_RIM) {
        o->z = FIXED(Z_RIM);
        o->mode = FLIPPER_FLIP;
        flip_towards_claw(g, o);
    }
}

static void flipper_flip(Game *g, Object *o) {
    if (o->breed == BREED_SPIRAL) {
        o->z -= g->flipper_speed;
        if (whole(o->z) <= Z_RIM) o->breed = BREED_SPIRAL_LANDED;
    }
    o->roll += (uint8_t)o->flip_step;
    int8_t left = (int8_t)(o->flip_target - (o->roll + 128));
    if (!left) {
        o->mode = FLIPPER_WAIT;
        o->pivot = 0;
        game_sound(g, 28, 2, 0);
        web_place(g, o);
    } else if (abs(left) > 52) {
        /* Early in the flip it still threatens the lane it is leaving. */
        if (o->from_lane >= 0 && claw_touched_by(g, o, o->from_lane)) game_capture(g, o);
    } else if (shot_hits(g, o)) {
        kill_for(g, o, 0);
    }
}

static void flipper_wait(Game *g, Object *o) {
    if (o->hops) { /* flippers from tankers scatter first */
        int direction = o->hops > 0 ? 1 : -1;
        o->hops -= (int8_t)direction;
        start_flip(g, o, direction);
        return;
    }
    if (shot_hits(g, o)) {
        kill_for(g, o, 0);
        return;
    }
    if (o->from_lane == TURNS_INTO_PULSAR) {
        o->kind = KIND_PULSAR;
        o->from_lane = 0;
        web_place(g, o);
        return;
    }
    if (o->from_lane < 0) {
        o->mode = FLIPPER_CLIMB;
        if (o->breed == BREED_SPIRAL) flip_towards_claw(g, o);
        return;
    }
    if (claw_touched_by(g, o, o->lane)) {
        game_capture(g, o);
        return;
    }
    if (--o->pause >= 0) return;
    o->pause = o->pause_reload;
    flip_towards_claw(g, o);
}

static void flipper_tick(Game *g, Object *o) {
    if (g->zap_tick == ZAP_READY) {
        shot_hits(g, o);
        kill_for(g, o, 0);
        return;
    }
    switch (o->mode) {
    case FLIPPER_CLIMB: flipper_climb(g, o); break;
    case FLIPPER_FLIP: flipper_flip(g, o); break;
    default: flipper_wait(g, o); break;
    }
}

static void flipper_defaults(const Game *g, Object *o) {
    o->hue = FLIPPER_HUES[g->level >> 4];
    o->pause = o->pause_reload = (int8_t)g->flip_pause;
}

/* Tankers -------------------------------------------------------------- */

/* `newflipper` */
static Object *flipper_from(Game *g, const Object *tanker, int direction) {
    Object *o = object_add(g);
    if (!o) return NULL;
    o->kind = KIND_FLIPPER;
    o->look = LOOK_FLIPPER;
    o->threat = 1;
    o->z = tanker->z;
    o->lane = tanker->lane;
    o->roll = tanker->roll;
    flipper_defaults(g, o);
    start_flip(g, o, direction);
    o->from_lane = FROM_NOWHERE;
    return o;
}

/* `superflip` */
static void maybe_mutate(Game *g, Object *o, int direction) {
    if (!o || game_random(g) >= g->super_chance) return;
    o->breed = BREED_SUPER;
    o->look = LOOK_SUPER_FLIPPER;
    o->pause = o->pause_reload = -1;
    o->hops = (int8_t)(direction * ((game_random(g) & 3) + 1));
    if (game_random(g) >= g->spiral_chance) return;
    o->breed = BREED_SPIRAL;
    o->look = LOOK_SPIRAL_FLIPPER;
}

static void start_crossing(Game *g, Object *o, int direction);

/* `newfuseball` */
static void fuseball_from(Game *g, const Object *tanker, int lane, int direction) {
    Object *o = object_add(g);
    if (!o) return;
    o->kind = KIND_FUSEBALL;
    o->look = LOOK_FUSEBALL;
    o->threat = 1;
    o->z = tanker->z;
    o->lane = (int16_t)(lane % g->web->lanes);
    o->timer = o->reload = 48;
    o->timer2 = (int16_t)g->fuse_cross_delay;
    Lane l = web_lane(g, o->lane);
    o->x = FIXED(l.x0);
    o->y = FIXED(l.y0);
    start_crossing(g, o, direction);
}

/* `opentanker` */
static void tanker_open(Game *g, Object *o) {
    game_score(g, 1);
    game_sound(g, 17, 3, 60);
    game_sound(g, 17, 3, 61);
    for (int direction = 1; direction >= -1; direction -= 2) {
        if (o->look == LOOK_FUSE_TANKER) {
            fuseball_from(g, o, direction > 0 ? o->lane + 1 : o->lane, direction);
            continue;
        }
        Object *child = flipper_from(g, o, direction);
        if (o->look == LOOK_FLIP_TANKER) {
            maybe_mutate(g, child, direction);
        } else if (child) {
            child->look = LOOK_PULSAR;
            child->hue = 255;
            child->pause = child->pause_reload = -1;
            child->from_lane = TURNS_INTO_PULSAR;
        }
    }
    enemy_kill(g, o);
    o->timer2 = 1; /* explodes as a sphere */
}

static void tanker_tick(Game *g, Object *o) {
    if (shot_hits(g, o)) {
        tanker_open(g, o);
        return;
    }
    o->z -= g->tanker_speed;
    if (whole(o->z) <= Z_RIM) {
        o->z = FIXED(Z_RIM);
        tanker_open(g, o);
    }
}

/* Spikes and Spikers --------------------------------------------------- */

static void spike_tick(Game *g, Object *o) {
    /* Collisions happen at the tip; the object itself sits at the far end. */
    Fixed base = o->z;
    o->z = base - FIXED(whole(o->size));
    if (g->wave == WAVE_LEAVING) {
        const Object *claw = &g->objects[g->claw];
        if (g->state != STATE_ZOOM_WEB) {
            o->z = base;
            return;
        }
        if (claw_in_lane(g, o) && whole(claw->z) < Z_BACK && whole(claw->z) >= whole(o->z)) {
            o->z = base;
            g->engine = ENGINE_OFF;
            game_pull_back(g);
            game_sound(g, 10, 50, 200);
            game_sound(g, 10, 50, 196);
            return;
        }
    }
    /* The Superzapper leaves spikes alone. */
    int zap = g->zap_tick;
    g->zap_tick = ZAP_IDLE;
    bool hit = shot_hits(g, o);
    g->zap_tick = zap;
    o->z = base;
    if (!hit) return;
    game_sound(g, 13, 2, (whole(o->size) & 511) + 524);
    game_score(g, 2);
    o->size -= FIXED(3);
    if (o->size >= 0) return;
    g->spikes[o->lane] = -1;
    g->enemy_reserve++;
    kill_for(g, o, 2);
}

/* `make_spike` */
static Object *spike_add(Game *g, int lane) {
    if (g->enemy_slots < 0) return NULL;
    Object *o = object_add(g);
    if (!o) return NULL;
    g->enemy_slots--;
    g->enemy_reserve--;
    g->spikes[lane] = object_index(g, o);
    o->kind = KIND_SPIKE;
    o->look = LOOK_SPIKE;
    o->z = FIXED(Z_BACK);
    o->lane = (int16_t)lane;
    o->hue = 143;
    o->size = FIXED(30);
    o->armoured = game_random(g) < g->spiral_chance;
    web_place(g, o);
    return o;
}

enum { SPIKER_CHOOSE, SPIKER_CLIMB, SPIKER_DESCEND };

/* `newspike`: start one in a free lane, else extend the shortest. */
static void spiker_choose(Game *g, Object *o) {
    int free_lanes[WEB_MAX_LANES], free_count = 0, shortest = -1, length = 200;
    for (int i = 0; i < g->web->lanes; i++) {
        if (g->spikes[i] < 0) {
            free_lanes[free_count++] = i;
        } else if (whole(g->objects[g->spikes[i]].size) <= length) {
            shortest = g->spikes[i];
            length = whole(g->objects[shortest].size);
        }
    }
    if (free_count && g->enemy_slots >= 0) {
        Object *spike = spike_add(g, free_lanes[game_random_below(g, free_count)]);
        if (spike) shortest = object_index(g, spike);
    }
    if (shortest < 0) {
        o->removal = FREE_ENEMY;
        g->spiker_slots++;
        return;
    }
    o->target = (int16_t)shortest;
    o->lane = g->objects[shortest].lane;
    o->mode = SPIKER_CLIMB;
    o->timer = 50;
    web_place(g, o);
}

static void spiker_tick(Game *g, Object *o) {
    o->roll += 4;
    if (shot_hits(g, o)) {
        g->spiker_slots++;
        kill_for(g, o, 0);
        return;
    }
    if (o->mode == SPIKER_CHOOSE) {
        spiker_choose(g, o);
        return;
    }
    fire_at_claw(g, o);
    if (o->mode == SPIKER_DESCEND) {
        o->z += g->spiker_speed;
        if (whole(o->z) >= Z_BACK) {
            o->z = FIXED(Z_BACK);
            o->mode = SPIKER_CHOOSE;
        }
        return;
    }
    o->z -= g->spiker_speed;
    Object *spike = &g->objects[o->target];
    if (whole(o->z) < Z_WEB - 70 || spike->kind != KIND_SPIKE) {
        o->mode = SPIKER_DESCEND;
        return;
    }
    if (Z_BACK - whole(o->z) <= whole(spike->size)) return;
    if (whole(spike->size + g->spiker_speed) < 150) spike->size += g->spiker_speed;
    if (--o->timer < 0) o->mode = SPIKER_DESCEND;
}

/* Fuseballs ------------------------------------------------------------ */

enum { FUSE_CLIMB, FUSE_CROSS };

/* `set_fuseleft`, `set_fuseright`: they ride lane edges and cross lanes. While
 * crossing, `lane` is the lane being crossed. */
static void start_crossing(Game *g, Object *o, int direction) {
    if (direction < 0) {
        int next = web_neighbour(g, o->lane, -1);
        if (next < 0) return;
        o->lane = (int16_t)next;
    }
    Lane l = web_lane(g, o->lane);
    o->vx = direction * FIXED(l.x1 - l.x0) / 16;
    o->vy = direction * FIXED(l.y1 - l.y0) / 16;
    o->steps = 15;
    o->direction = (int8_t)direction;
    o->mode = FUSE_CROSS;
}

static void fuseball_tick(Game *g, Object *o) {
    if (g->zap_tick != ZAP_IDLE && shot_hits(g, o)) {
        effect_bonus(g, o);
        return;
    }
    o->roll += 2;
    game_random(g); /* the original chose between two classic shapes here */
    if (o->mode == FUSE_CLIMB) {
        if (whole(o->z) >= Z_RIM) o->z -= g->fuseball_speed;
        if (--o->timer >= 0) return;
        o->timer = o->reload;
        start_crossing(g, o, web_direction(g, o->lane, g->objects[g->claw].lane));
        return;
    }
    if (o->steps >= 4 && o->steps <= 12 && shot_hits(g, o)) {
        effect_bonus(g, o);
        return;
    }
    if (whole(o->z) <= Z_RIM && g->wave != WAVE_LEAVING && claw_touched_by(g, o, o->lane)) {
        fry_claw(g);
        return;
    }
    if (--o->timer2 >= 0) return;
    o->timer2 = (int16_t)g->fuse_cross_delay;
    o->x += o->vx;
    o->y += o->vy;
    if (--o->steps >= 0) return;
    o->mode = FUSE_CLIMB;
    if (o->direction > 0) {
        int next = web_neighbour(g, o->lane, 1);
        if (next < 0) return; /* rests on the last edge of an open web */
        o->lane = (int16_t)next;
    }
    Lane l = web_lane(g, o->lane);
    o->x = FIXED(l.x0);
    o->y = FIXED(l.y0);
}

/* Pulsars -------------------------------------------------------------- */

enum { SPARK_DELAY = 4, PULSE_DEADLY = 7 };

static void pulsar_tick(Game *g, Object *o) {
    o->z -= FIXED(0.5);
    if (g->wave == WAVE_LEAVING) return;
    if (shot_hits(g, o)) {
        kill_for(g, o, 3);
        return;
    }
    if (whole(o->z) < Z_RIM) { /* `lanetop`: splits into two sparks */
        o->kind = KIND_SPARK;
        o->timer = o->reload = SPARK_DELAY;
        o->direction = -1;
        Object *twin = object_add(g);
        if (!twin) return;
        g->enemy_slots--;
        int8_t prev = twin->prev, next = twin->next;
        *twin = *o;
        twin->prev = prev;
        twin->next = next;
        twin->direction = 1;
        return;
    }
    if (g->pulse_phase != PULSE_DEADLY) return;
    if (!g->pulse_sounded) game_sound(g, 7, 51, 500);
    g->pulse_sounded = true;
    if (claw_in_lane(g, o)) fry_claw(g);
}

/* `run_pspark` */
static void spark_tick(Game *g, Object *o) {
    if (claw_touched_by(g, o, o->lane)) {
        fry_claw(g);
        return;
    }
    if (shot_hits(g, o)) {
        kill_for(g, o, 0);
        return;
    }
    if (--o->timer >= 0) return;
    o->timer = o->reload;
    int next = web_neighbour(g, o->lane, o->direction);
    if (next < 0) {
        o->direction = -o->direction;
        next = web_neighbour(g, o->lane, o->direction);
    }
    o->lane = (int16_t)next;
    web_place(g, o);
}

/* Mirrors -------------------------------------------------------------- */

/* `rumirr` */
static void mirror_tick(Game *g, Object *o) {
    o->roll += 1;
    if (whole(o->z) > Z_WEB - 40) o->z -= o->vz;
    Object *bullet = bullet_touching(g, o);
    if (!bullet) return;
    if (--o->armour >= 0) o->z += o->vz * 16;
    if (o->armour < 0 || whole(o->z) > Z_BACK) {
        effect_bonus(g, o);
        return;
    }
    game_sound(g, 19, 3, 0);
    bullet->kind = KIND_REFLECTED_SHOT;
    bullet->look = LOOK_REFLECTED_SHOT;
    bullet_remove_from_slot(g, bullet);
}

/* Alien Droids --------------------------------------------------------- */

/* `gstartmove` */
static void adroid_choose(Game *g, Object *o) {
    int next = web_neighbour(g, o->lane, o->direction);
    if (next < 0) {
        o->direction = -o->direction;
        next = web_neighbour(g, o->lane, o->direction);
    }
    Lane from = web_lane(g, o->lane), to = web_lane(g, next);
    o->vx = FIXED(to.mid_x - from.mid_x) / 16;
    o->vy = FIXED(to.mid_y - from.mid_y) / 16;
    o->to_lane = (int16_t)next;
    o->steps = 16;
    o->mode = ADROID_MOVE;
}

static void adroid_tick(Game *g, Object *o) {
    o->roll -= 2;
    if (o->mode == ADROID_CLIMB) {
        Object *bullet = bullet_touching(g, o);
        if (!bullet) {
            o->z -= g->flipper_speed * 2;
            if (whole(o->z) < Z_WEB - 95) o->mode = ADROID_CHOOSE;
            return;
        }
        bullet_splash(g, bullet);
        o->z += g->flipper_speed * 32; /* knocked back; off the web is fatal */
        if (whole(o->z) >= Z_BACK) effect_bonus(g, o);
        return;
    }
    if (shot_hits(g, o)) {
        effect_bonus(g, o);
        return;
    }
    if (o->mode == ADROID_CHOOSE) {
        adroid_choose(g, o);
    } else if (o->mode == ADROID_MOVE) {
        if (--o->timer2 >= 0) return;
        o->timer2 = 2;
        o->x += o->vx;
        o->y += o->vy;
        if (o->steps == 8) o->lane = o->to_lane;
        if (--o->steps == 0) o->mode = ADROID_ZAP;
    } else if (g->wave != WAVE_LEAVING) {
        if (claw_in_lane(g, o)) {
            fry_claw(g);
            return;
        }
        o->roll += 3;
        if (--o->timer) return;
        o->timer = o->reload;
        o->mode = ADROID_CHOOSE;
    }
}

/* ---------------------------------------------------------------------- */

/* Kinds in wave data, which index the original `inits` table. */
enum {
    SPAWN_FLIPPER,
    SPAWN_TANKER,
    SPAWN_SPIKER,
    SPAWN_FUSEBALL,
    SPAWN_PULSAR,
    SPAWN_FUSE_TANKER,
    SPAWN_PULSAR_TANKER,
    SPAWN_SUPER_FLIPPER,
    SPAWN_MIRROR,
    SPAWN_ADROID,
    SPAWN_BEAST,
    SPAWN_SPIRAL_FLIPPER,
};

static void spawn_flipper(Game *g, int kind) {
    if (kind == SPAWN_FLIPPER && game_random(g) < g->wave_super_chance) kind = SPAWN_SUPER_FLIPPER;
    if (g->enemy_slots < 0) return;
    Object *o = arrive(g, KIND_FLIPPER, LOOK_FLIPPER, game_random_below(g, g->web->lanes));
    if (!o) return;
    g->enemy_slots--;
    flipper_defaults(g, o);
    if (kind == SPAWN_FLIPPER) return;
    o->pause = o->pause_reload = -1;
    if (kind == SPAWN_SUPER_FLIPPER) {
        o->breed = BREED_SUPER;
        o->look = LOOK_SUPER_FLIPPER;
    } else if (kind == SPAWN_BEAST) {
        o->breed = BREED_BEAST;
        o->look = LOOK_BEAST;
        o->armour = 2;
    } else {
        o->breed = BREED_SPIRAL;
        o->look = LOOK_SPIRAL_FLIPPER;
        o->mode = FLIPPER_WAIT;
    }
}

static void spawn_tanker(Game *g, Look look) {
    if (g->enemy_slots < 2) return;
    if (arrive(g, KIND_TANKER, look, game_random_below(g, g->web->lanes - 2) + 1))
        g->enemy_slots -= 3; /* its contents need room too */
}

static void spawn_spiker(Game *g) {
    if (g->enemy_slots < 0 || g->spiker_slots < 0) return;
    Object *o = arrive(g, KIND_SPIKER, LOOK_SPIKER, game_random_below(g, g->web->lanes));
    if (!o) return;
    g->enemy_slots--;
    g->spiker_slots--;
    o->approaching = false;
    o->z = FIXED(Z_BACK);
    o->hue = 143;
}

void enemy_spawn(Game *g, int kind) {
    Object *o;
    switch (kind) {
    case SPAWN_TANKER: spawn_tanker(g, LOOK_FLIP_TANKER); return;
    case SPAWN_FUSE_TANKER: spawn_tanker(g, LOOK_FUSE_TANKER); return;
    case SPAWN_PULSAR_TANKER: spawn_tanker(g, LOOK_PULSAR_TANKER); return;
    case SPAWN_SPIKER: spawn_spiker(g); return;
    case SPAWN_FUSEBALL:
    case SPAWN_PULSAR:
    case SPAWN_MIRROR:
    case SPAWN_ADROID: break;
    default: spawn_flipper(g, kind); return;
    }
    if (g->enemy_slots < 0) return;
    int lane = game_random_below(g, g->web->lanes);
    if (kind == SPAWN_FUSEBALL) {
        if (!(o = arrive(g, KIND_FUSEBALL, LOOK_FUSEBALL, lane))) return;
        Lane l = web_lane(g, lane);
        o->x = FIXED(l.x0);
        o->y = FIXED(l.y0);
        o->timer = o->reload = 48;
        o->timer2 = (int16_t)g->fuse_cross_delay;
    } else if (kind == SPAWN_PULSAR) {
        if (!(o = arrive(g, KIND_PULSAR, LOOK_PULSAR, lane))) return;
        o->hue = 255;
    } else if (kind == SPAWN_MIRROR) {
        if (!(o = arrive(g, KIND_MIRROR, LOOK_MIRROR, lane))) return;
        o->vz = g->fuseball_speed;
        o->armour = 4;
    } else {
        if (!(o = arrive(g, KIND_ADROID, LOOK_ADROID, lane))) return;
        o->mode = ADROID_CLIMB;
        o->direction = game_random(g) < 128 ? -1 : 1;
        o->timer = o->reload = 32;
        o->timer2 = 2;
    }
    g->enemy_slots--;
}

void enemy_tick(Game *g, Object *o) {
    switch (o->kind) {
    case KIND_FLIPPER: flipper_tick(g, o); break;
    case KIND_TANKER: tanker_tick(g, o); break;
    case KIND_SPIKE: spike_tick(g, o); break;
    case KIND_SPIKER: spiker_tick(g, o); break;
    case KIND_FUSEBALL: fuseball_tick(g, o); break;
    case KIND_PULSAR: pulsar_tick(g, o); break;
    case KIND_SPARK: spark_tick(g, o); break;
    case KIND_MIRROR: mirror_tick(g, o); break;
    case KIND_ADROID: adroid_tick(g, o); break;
    }
}
