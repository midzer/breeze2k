/* The claw, its shots, the Superzapper and the AI droid. */
#include "game/game.h"

#include <stddef.h>

enum { REZ_GAP = -16 * 256, CLAW_TOP_SPEED = 0x6000, CLAW_ACCELERATION = 0x400 };

/* Claw ----------------------------------------------------------------- */

/* `setclaw` */
void claw_add(Game *g) {
    Object *o = object_add(g);
    g->claw = object_index(g, o);
    o->kind = KIND_CLAW_REZ;
    o->z = FIXED(Z_RIM);
    o->lane = g->web->first_lane;
    o->hue = 255;
    o->timer = o->reload = 3;
    o->depth_gap = REZ_GAP;
    g->jump_speed = 0;
}

/* `domove`: slides along the web and keeps the claw on its surface. */
static void claw_move(Game *g, Object *o) {
    int32_t at = o->lane * 65536 + o->lane_part + o->vx;
    int lanes = g->web->lanes;
    bool stay = false;
    if (at < 0) {
        stay = !g->web->closed;
        at = (lanes - 1) * 65536 + (at & 0xffff);
    } else if (at >= lanes * 65536) {
        stay = !g->web->closed;
        at &= 0xffff;
    }
    if (!stay) {
        o->lane = (int16_t)(at >> 16);
        o->lane_part = (uint16_t)at;
    }
    web_place(g, o);
}

/* `clawcon` */
static void claw_steer(Game *g, Object *o, unsigned buttons) {
    int direction = buttons & BUTTON_LEFT ? -1 : buttons & BUTTON_RIGHT ? 1 : 0;
    if (!direction || (direction < 0 && o->vx > 0) || (direction > 0 && o->vx < 0)) {
        o->vx = 0; /* stops for a tick before reversing */
    } else {
        Fixed speed = o->vx + direction * CLAW_ACCELERATION;
        if (speed >= -CLAW_TOP_SPEED && speed <= CLAW_TOP_SPEED) o->vx = speed;
    }
    claw_move(g, o);
}

/* `frab` */
static void bullet_add(Game *g, const Object *from, bool droid) {
    int slot = -1;
    for (int i = 0; i < g->bullet_slots && slot < 0; i++) {
        int s = (g->bullet_cursor + i) % g->bullet_slots;
        if (g->bullets[s] < 0) slot = s;
    }
    Object *o = slot >= 0 ? object_add(g) : NULL;
    if (!o) return;
    g->bullet_cursor = (slot + 1) % g->bullet_slots;
    g->bullets[slot] = (int8_t)object_index(g, o);
    o->slot = (int8_t)slot;
    o->kind = KIND_BULLET;
    o->look = g->laser ? LOOK_LASER : droid ? LOOK_DROID_SHOT : LOOK_BULLET;
    o->x = from->x;
    o->y = from->y;
    o->z = from->z;
    o->lane = from->lane;
    o->hue = 0x88;
    o->size = FIXED(1);
    o->droid_owned = droid;
    droid ? g->droid_shots-- : g->player_shots--;
    game_sound(g, g->laser ? 11 : 5, 1, 0);
}

/* `sclawr`, `chek4jump` */
static void claw_jump(Game *g, Object *o, unsigned buttons) {
    if (g->jump_speed) {
        Fixed speed = g->jump_speed;
        o->z += speed;
        g->view_z = o->z - FIXED(Z_RIM);
        g->jump_speed += 0xc11;
        if (speed < 0 || whole(o->z) < Z_RIM) return;
        o->z = FIXED(Z_RIM);
        g->jump_speed = 0;
        g->view_z &= ~0x3ffff;
    }
    if (g->wave != WAVE_LEAVING && g->jump_enabled && (buttons & BUTTON_JUMP)) {
        g->jump_speed = FIXED(-2);
        game_sound(g, 6, 0, 0);
    }
}

void claw_tick(Game *g, Object *o, unsigned buttons) {
    if ((buttons & BUTTON_FIRE) && --o->timer < 0) {
        o->timer = o->reload;
        if (g->player_shots >= 0) bullet_add(g, o, false);
    }
    claw_jump(g, o, buttons);
    claw_steer(g, o, buttons);
}

/* `srezclaw`: four outlines converge into the solid claw. It works meanwhile. */
void claw_rez_tick(Game *g, Object *o, unsigned buttons) {
    bool droid = object_index(g, o) != g->claw;
    o->look = droid ? LOOK_DROID : LOOK_CLAW_REZ;
    o->depth_gap += 0x40;
    if (!o->depth_gap) {
        if (droid) {
            o->kind = KIND_DROID;
        } else {
            o->kind = KIND_CLAW;
            o->look = LOOK_CLAW;
            o->threat = -1;
        }
    }
    if (droid) droid_tick(g, o);
    else claw_tick(g, o, buttons);
}

/* `czoom1`: still steers and fires while on the web, to get past the spikes. */
void claw_zoom1_tick(Game *g, Object *o, unsigned buttons) {
    g->engine_pitch++;
    o->z += g->zoom_speed;
    if (whole(o->z) >= Z_BACK) {
        zapper_stop(g);
        o->kind = KIND_CLAW_ZOOM2;
        o->depth_gap = 0;
        o->hue |= 8;
        g->claw_dash = 0;
    } else {
        claw_tick(g, o, buttons);
    }
}

void claw_zoom2_tick(Game *g, Object *o) {
    o->look = LOOK_CLAW_REZ;
    g->engine_pitch++;
    o->z += g->zoom_speed + g->claw_dash;
    o->roll += 4;
    o->depth_gap -= 0x40;
}

/* `ouch` */
void claw_zap(Game *g) {
    Object *o = &g->objects[g->claw];
    o->look = LOOK_ZAPPED;
    o->vx = 0;
    o->depth_gap = 0;
    zapper_stop(g);
    g->laser = g->jump_enabled = false;
    g->powerups_taken = 0;
    g->shot_speed = FIXED(3.5);
    g->web_glow_target = 0;
    g->state = STATE_ZAPPED;
    game_sound(g, 10, 50, 200);
    game_sound(g, 10, 50, 196);
}

bool claw_touched_by(const Game *g, const Object *o, int lane) {
    const Object *claw = &g->objects[g->claw];
    int gap = whole(o->z) - whole(claw->z);
    return claw->threat && claw->lane == lane && gap >= -2 && gap <= 2;
}

bool claw_in_lane(const Game *g, const Object *o) {
    const Object *claw = &g->objects[g->claw];
    return claw->threat && claw->lane == o->lane && whole(claw->z) >= Z_RIM;
}

/* Bullets -------------------------------------------------------------- */

void bullet_remove_from_slot(Game *g, Object *bullet) {
    if (bullet->slot >= 0) g->bullets[bullet->slot] = -1;
    bullet->slot = -1;
}

void bullet_tick(Game *g, Object *o) {
    if (o->kind == KIND_SPLASH) {
        o->timer += 3;
        if (o->timer > 30) o->removal = FREE_BULLET;
        return;
    }
    if (o->kind == KIND_DEAD_BULLET) {
        o->removal = FREE_BULLET;
        return;
    }
    o->roll += 8;
    o->hue += 0x30;
    o->z += g->shot_speed;
    if (whole(o->z) >= Z_BACK) {
        bullet_remove_from_slot(g, o);
        o->removal = FREE_BULLET;
    }
}

/* `dxle` */
void bullet_splash(Game *g, Object *bullet) {
    bullet_remove_from_slot(g, bullet);
    bullet->kind = KIND_SPLASH;
    bullet->look = LOOK_SPLASH;
    bullet->timer = 8;
    bullet->roll = (uint8_t)game_random(g);
}

Object *bullet_touching(Game *g, const Object *o) {
    for (int i = 0; i < g->bullet_slots; i++) {
        if (g->bullets[i] < 0) continue;
        Object *bullet = &g->objects[g->bullets[i]];
        int gap = whole(bullet->z) - whole(o->z);
        if (bullet->lane == o->lane && gap > -6 && gap < 6) return bullet;
    }
    return NULL;
}

/* `colok`: lasers fly on through enemies; shots are spent. */
static bool bullet_hits(Game *g, const Object *o) {
    Object *bullet = bullet_touching(g, o);
    if (!bullet) return false;
    bool laser = bullet->look == LOOK_LASER;
    if (o->kind == KIND_SPIKE) {
        if (laser && !o->armoured) return true;
        bullet_splash(g, bullet);
        return laser || !o->armoured;
    }
    if (!laser) {
        bullet_remove_from_slot(g, bullet);
        bullet->kind = KIND_DEAD_BULLET;
    }
    return true;
}

/* Superzapper ---------------------------------------------------------- */

void zapper_stop(Game *g) { g->zapping = g->bolt = g->zap_all = false; }

/* `fire` */
void zapper_fire(Game *g) {
    if (g->zaps_left < 0 || g->zapping) return;
    if (--g->zaps_left >= 0) game_message(g, MESSAGE_EAT_ELECTRIC);
    g->zapping = true;
    game_sound(g, 7, 10, 0);
}

bool shot_hits(Game *g, const Object *o) {
    if (g->zap_tick == ZAP_READY && (o->kind != KIND_ENEMY_SHOT || g->zaps_left >= 0)) {
        if (!g->zap_all) g->zap_tick = ZAP_HIT; /* one victim per zap */
        g->bolt = true;
        g->bolt_x = o->x;
        g->bolt_y = o->y;
        g->bolt_z = o->z;
        return true;
    }
    return bullet_hits(g, o);
}

/* AI droid ------------------------------------------------------------- */

/* `mkdroid` */
void droid_add(Game *g) {
    Object *o = object_add(g);
    if (!o) return;
    o->kind = KIND_CLAW_REZ;
    o->z = FIXED(Z_WEB - 90);
    o->lane = (int16_t)((g->web->first_lane + 2) % g->web->lanes);
    o->hue = 136;
    o->depth_gap = REZ_GAP;
    web_place(g, o);
}

/* `rundroid`: heads for the enemy nearest to the rim. */
void droid_tick(Game *g, Object *o) {
    o->roll += 1;
    o->pitch += 2;
    o->yaw += 3;
    if (g->wave == WAVE_LEAVING) {
        o->removal = FREE_NOTHING;
        return;
    }
    if (--g->droid_fire_timer < 0) {
        g->droid_fire_timer = 5;
        if (g->droid_shots >= 0 && o->kind == KIND_DROID) bullet_add(g, o, true);
    }
    if (!o->steps) {
        int next = web_neighbour(g, o->lane, web_direction(g, o->lane, g->nearest_enemy_lane));
        if (next < 0) next = o->lane;
        Lane from = web_lane(g, o->lane), to = web_lane(g, next);
        o->vx = FIXED(to.mid_x - from.mid_x) / 16;
        o->vy = FIXED(to.mid_y - from.mid_y) / 16;
        o->to_lane = (int16_t)next;
        o->steps = 16;
        return;
    }
    o->x += o->vx;
    o->y += o->vy;
    if (--o->steps == 8) o->lane = o->to_lane;
}
