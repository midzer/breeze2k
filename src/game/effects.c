/* Explosions, power-ups and reward graphics. */
#include "game/game.h"

/* `dpring` */
void effect_ring(Object *o) {
    o->kind = KIND_RING;
    o->look = LOOK_RING;
    o->timer = 0;
}

void effect_sphere(Object *o) {
    o->kind = KIND_SPHERE;
    o->look = LOOK_SPHERE;
    o->threat = 0;
    o->size = FIXED(1);
}

void effect_bonus(Game *g, Object *o) {
    int which = game_random_below(g, 3);
    game_score(g, 4 + which);
    game_sound(g, 8, 3, 0);
    o->kind = KIND_BONUS;
    o->look = LOOK_BONUS;
    o->threat = 0;
    o->timer = (int16_t)which;
    o->size = FIXED(2);
    o->vz = FIXED(8);
}

/* `any_pixex`, `do_oneup`: large graphics that fly past the camera. */
void effect_reward(Game *g, Look look) {
    Object *o = object_add(g);
    if (!o) return;
    o->kind = KIND_REWARD;
    o->look = look;
    o->z = FIXED(Z_WEB + 100);
    o->vx = g->view_x_target >> 5;
    o->vy = g->view_y_target >> 5;
    o->timer = 150;
}

void effect_tick(Game *g, Object *o) {
    (void)g;
    switch (o->kind) {
    case KIND_RING:
        if (++o->timer > 50) o->removal = FREE_ENEMY;
        break;
    case KIND_BONUS:
        o->vz -= FIXED(0.5);
        if (o->vz >= 0 && whole(o->z) < Z_BACK) {
            o->z += o->vz;
            break;
        }
        o->size += FIXED(1);
        if (whole(o->size) >= 64) o->removal = FREE_ENEMY;
        break;
    case KIND_SPHERE:
        o->size += FIXED(2);
        if (whole(o->size) >= 64) o->removal = FREE_ENEMY;
        break;
    case KIND_REWARD:
        o->z -= FIXED(1);
        o->x += o->vx;
        o->y += o->vy;
        if (--o->timer < 0) o->removal = FREE_NOTHING;
        break;
    }
}

/* Power-ups */

void powerup_add_from(Game *g, Object *o) {
    game_sound(g, 9, 3, 0);
    web_place(g, o);
    o->kind = KIND_POWERUP;
    o->look = LOOK_POWERUP;
    o->threat = 0;
    o->mode = POWERUP_FORMING;
    o->timer = 300; /* diameter of the ring that closes in on it */
    o->timer2 = 10; /* radius of the trailing rings */
    if (g->level <= 3) game_message(g, MESSAGE_COLLECT_POWERUPS);
}

/* `suprise` */
static void surprise(Game *g) {
    if (game_random(g) <= 8) {
        g->zapping = g->zap_all = true;
        game_message(g, MESSAGE_OUTTA_HERE);
        g->skipping = true;
        game_score(g, 13);
        effect_reward(g, LOOK_EXCELLENT);
        game_begin_exit(g);
    } else {
        effect_reward(g, LOOK_2000);
        game_score(g, 12);
    }
}

static void add_droid(Game *g) {
    g->bullet_slots = MAX_BULLETS;
    droid_add(g);
}

/* `doita` */
static void collect(Game *g, Object *o) {
    static const uint8_t MESSAGES[8] = {
        MESSAGE_PARTICLE_LASER, MESSAGE_ZAPPO,  MESSAGE_JUMP,  MESSAGE_OUTSTANDING,
        MESSAGE_AI_DROID,       MESSAGE_WICKED, MESSAGE_ZAPPO, MESSAGE_DUDE,
    };
    game_sound(g, 9, 3, 428);
    o->mode = POWERUP_TAKEN;
    bool leaving = g->wave == WAVE_LEAVING;
    if (!leaving && g->early_droid == 1) {
        g->early_droid = -1;
        game_message(g, MESSAGE_AI_DROID);
        add_droid(g);
        return;
    }
    if (leaving) {
        if (!g->early_droid) { /* caught on the way out: a droid on the next web */
            g->early_droid = 1;
            game_message(g, MESSAGE_YES);
            g->engine = ENGINE_YES;
            return;
        }
        g->powerups_taken = 1;
    }
    if (g->powerups_taken == 4 && g->early_droid < 0) g->powerups_taken++;

    int which = g->powerups_taken;
    if (which == 5) {
        int needed = g->warp_tokens_needed < 0 ? 0 : g->warp_tokens_needed;
        game_message(g, (MessageId)(MESSAGE_WARP_ENABLED + needed));
    } else {
        game_message(g, (MessageId)MESSAGES[which]);
    }
    if (g->powerups_taken < 7) g->powerups_taken++;

    switch (which) {
    case 0:
        g->laser = true;
        g->shot_speed = FIXED(4.5);
        g->objects[g->claw].timer = g->objects[g->claw].reload = 2;
        break;
    case 2: g->jump_enabled = true; break;
    case 4: add_droid(g); break;
    case 5:
        if (g->warp_tokens_needed >= 0) g->warp_tokens_needed--;
        effect_reward(g, LOOK_EXCELLENT);
        game_sound(g, 21, 90, 0);
        g->zapping = true;
        if (g->zaps_left < 0) g->zaps_left = 0;
        break;
    default: surprise(g); break;
    }
}

void powerup_tick(Game *g, Object *o) {
    if (o->mode == POWERUP_FORMING) {
        o->timer -= 4;
        if (o->timer < 0) o->mode = POWERUP_WAITING;
        return;
    }
    if (o->mode == POWERUP_TAKEN) {
        o->timer2 += 5;
        if (o->timer2 >= 255) o->removal = FREE_ENEMY;
        return;
    }
    if (claw_in_lane(g, o)) {
        int ahead = whole(o->z) - whole(g->objects[g->claw].z);
        if (ahead >= 0 && ahead <= 32) {
            collect(g, o);
            return;
        }
    }
    o->z -= FIXED(1.5);
    if (whole(o->z) < Z_RIM) effect_ring(o);
}
