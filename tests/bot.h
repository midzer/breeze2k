/* A scripted player. bot_buttons chases the nearest enemy; bot_careful also
 * tries its moves on copies of the game first and takes one that survives. */
#ifndef BREEZE_BOT_H
#define BREEZE_BOT_H

#include "game/game.h"

static inline unsigned bot_buttons(const Game *g) {
    unsigned buttons = BUTTON_FIRE;
    if (g->state != STATE_PLAY && g->state != STATE_ZOOM_WEB) return 0;
    const Object *claw = &g->objects[g->claw];

    int target = -1, nearest = 1000, close = 0;
    for (int i = g->first_object; i >= 0; i = g->objects[i].next) {
        const Object *o = &g->objects[i];
        int z = whole(o->z);
        if (o->kind == KIND_POWERUP && z < 80) z = -1;
        else if (o->threat <= 0 || o->kind == KIND_ENEMY_SHOT) continue;
        if (o->threat > 0 && z < Z_RIM + 12) close++;
        if (z < nearest) nearest = z, target = o->lane;
    }
    if (close >= 3) buttons |= BUTTON_ZAP;
    if (g->state == STATE_ZOOM_WEB) { /* find a lane without a spike */
        target = -1;
        for (int d = 0; d < g->web->lanes && target < 0; d++)
            for (int s = -1; s <= 1; s += 2) {
                int lane = claw->lane + d * s;
                if (g->web->closed) lane = (lane + g->web->lanes) % g->web->lanes;
                if (lane >= 0 && lane < g->web->lanes && g->spikes[lane] < 0) target = lane;
            }
    }
    if (target >= 0 && target != claw->lane)
        buttons |= web_direction(g, claw->lane, target) < 0 ? BUTTON_LEFT : BUTTON_RIGHT;
    return buttons;
}

enum { BOT_HOLD = 4, BOT_HORIZON = 60 };

/* Ticks survived when holding `move`, then `after`. */
static inline int bot_try(const Game *g, unsigned move, int hold, unsigned after) {
    static Game copy;
    copy = *g;
    for (int i = 0; i < BOT_HORIZON; i++) {
        game_tick(&copy, i < hold ? move : after);
        if (copy.state == STATE_CAPTURED || copy.state == STATE_ZAPPED ||
            copy.state == STATE_PULL_BACK)
            return i;
    }
    return BOT_HORIZON;
}

/* Allows for dodging afterwards, without which nobody would shoot a Mirror. */
static inline int bot_survives(const Game *g, unsigned move, int hold) {
    static const unsigned AFTER[] = {BUTTON_FIRE, BUTTON_LEFT, BUTTON_RIGHT};
    int best = 0;
    for (int i = 0; i < 3 && best < BOT_HORIZON; i++) {
        int ticks = bot_try(g, move, hold, AFTER[i]);
        if (ticks > best) best = ticks;
    }
    return best;
}

/* Speeds up towards a point as long as there is room to brake. */
static inline int bot_steer(float distance, float speed, float acceleration, float tolerance) {
    float stop = speed * (speed < 0 ? -speed : speed) / (2 * acceleration);
    float error = distance - stop;
    return error > tolerance ? 1 : error < -tolerance ? -1 : 0;
}

/* Tries steering one way for a while and then towards each gate in turn, on
 * one axis in world units. Returns how well that passes the next gates.
 * Steering stops the ship at a height of 40; gates beyond that are reached by
 * letting go before and coasting. */
static inline float bot_try_gates(const Warp *w, bool vertical, int first, int hold) {
    enum { LOOK_AHEAD = 4 };
    float unit = vertical ? 65536.0f * 8 : 65536.0f;
    float acceleration = 1 / 16.0f, friction = vertical ? 1 / 64.0f : 1 / 32.0f;
    float limit = vertical ? 1 : 2, speed = w->speed / 65536.0f;
    const Axis *axis = vertical ? &w->y : &w->x;
    float position = (axis->position - (vertical ? 0 : FIXED(160))) / unit;
    float velocity = axis->velocity / unit, result = 0;
    float travelled = 0;
    for (int n = 0; n < LOOK_AHEAD; n++) {
        Gate gate = n < w->gate_count ? w->gates[n] : warp_course_gate(w, n - w->gate_count);
        float gate_z = gate.z / 65536.0f;
        if (gate.type == GATE_NONE) return result + 100 * (LOOK_AHEAD - n);
        float target = vertical ? gate.y : gate.x;
        for (; gate_z - travelled > 2; travelled += speed) {
            int steer = first;
            if (hold-- <= 0) {
                float distance = target - position;
                steer = bot_steer(distance, velocity, acceleration, 1);
                bool coasts_there = velocity * distance > 0 &&
                                    velocity * velocity / (2 * friction) > distance * steer - 4;
                if (vertical && (target > 38 || target < -38) && coasts_there) steer = 0;
            }
            if (vertical && (steer > 0 ? position >= 40 : steer && position < -40)) velocity = 0;
            else if (steer) velocity += steer * acceleration;
            else if (velocity > friction) velocity -= friction;
            else if (velocity < -friction) velocity += friction;
            else velocity = 0;
            if (velocity > limit) velocity = limit;
            if (velocity < -limit) velocity = -limit;
            position += velocity;
        }
        float miss = target > position ? target - position : position - target;
        if (miss > 7.5f) return result - miss;
        result += 100 - miss;
        if (gate.type == GATE_BOOST) speed *= 1.125f;
        if (vertical && gate.type == GATE_UP) velocity = -1;
        if (vertical && gate.type == GATE_DOWN) velocity = 1;
    }
    return result;
}

static inline int bot_axis(const Warp *w, bool vertical) {
    static const int HOLDS[] = {4, 12, 24, 40, 70};
    int best_steer = 0;
    float best = -1e9f;
    for (int steer = -1; steer <= 1; steer++)
        for (int h = 0; h < 5; h++) {
            float value = bot_try_gates(w, vertical, steer, HOLDS[h]);
            if (value > best) best = value, best_steer = steer;
        }
    return best_steer;
}

/* Tries two moves, then chasing the track; the sum of squared misses. */
static inline float bot_try_track(const Warp *w, const float *track, int count, int first, int hold,
                                  int second) {
    float tempo = w->tempo / 5.0f, acceleration = tempo * tempo / 16, limit = 4 * tempo;
    float roll = 0, velocity = w->roll.velocity / 65536.0f, cost = 0;
    for (int i = 1; i < count; i++) {
        float drift = track[i] - track[i - 1];
        int steer = i <= hold       ? first
                    : i <= hold * 2 ? second
                                    : bot_steer(track[i] - roll, velocity - drift, acceleration, 2);
        velocity += steer * acceleration;
        if (velocity > limit) velocity = limit;
        if (velocity < -limit) velocity = -limit;
        roll += velocity;
        float miss = track[i] - roll;
        cost += miss * miss + (miss > 30 || miss < -30 ? 5000 : 0);
    }
    /* Where the ship ends up once it has matched the track's speed. */
    float drift = track[count - 1] - track[count - 2], slip = velocity - drift;
    float end = track[count - 1] - roll - slip * (slip < 0 ? -slip : slip) / (2 * acceleration);
    return cost + (end > 30 || end < -30 ? 100 * end * end : 0);
}

static inline int bot_tunnel(const Warp *w) {
    enum { ROWS = 54, MAX_TICKS = 100 };
    static const int HOLDS[] = {2, 8, 16, 24, 36};
    float track[MAX_TICKS], per_tick = w->rows_per_tick / 65536.0f;
    int count = 0;
    track[0] = (float)warp_track_offset(w);
    while (++count < MAX_TICKS && count * per_tick < ROWS) {
        uint32_t row = w->row + 8 + (uint32_t)(count * per_tick);
        int turn = w->rows[row % TUNNEL_ROWS][TUNNEL_TRACK].turn - whole(w->roll.position);
        track[count] = track[count - 1] + (int8_t)(uint8_t)(turn - (int)track[count - 1]);
    }
    int best_steer = 0;
    float best = 1e30f;
    for (int first = -1; first <= 1; first++)
        for (int second = -1; second <= 1; second++)
            for (int h = 0; h < 5; h++) {
                float cost = bot_try_track(w, track, count, first, HOLDS[h], second);
                if (cost < best) best = cost, best_steer = first;
            }
    return best_steer;
}

/* Flies through all bonus zones. */
static inline unsigned bot_warp(const Game *g) {
    static unsigned buttons;
    const Warp *w = &g->warp;
    int x, y = 0;
    if (w->phase != WARP_FLYING) return 0;
    if (w->zone != ZONE_TUNNEL && g->ticks % 2) return buttons;
    if (w->zone == ZONE_TUNNEL) {
        x = bot_tunnel(w);
    } else {
        x = bot_axis(w, false);
        y = bot_axis(w, true);
    }
    buttons = (x < 0 ? BUTTON_LEFT
               : x   ? BUTTON_RIGHT
                     : 0) |
              (y < 0 ? BUTTON_UP
               : y   ? BUTTON_DOWN
                     : 0);
    return buttons;
}

typedef struct {
    unsigned buttons;
    int hold;
} Bot;

static inline unsigned bot_careful(Bot *bot, const Game *g) {
    static const unsigned MOVES[] = {0, BUTTON_LEFT, BUTTON_RIGHT, BUTTON_JUMP, BUTTON_ZAP};
    static const int HOLDS[] = {BOT_HOLD, 12, 24, 44};
    if (g->state == STATE_WARP) return bot_warp(g);
    if (g->state != STATE_PLAY && g->state != STATE_ZOOM_WEB) {
        bot->hold = 0;
        return 0;
    }
    if (--bot->hold > 0) return bot->buttons;
    bot->hold = BOT_HOLD;
    bot->buttons = bot_buttons(g);
    int best = bot_survives(g, bot->buttons, BOT_HOLD);
    for (int m = 0; m < 5; m++)
        for (int h = 0; h < 4 && best < BOT_HORIZON; h++) {
            unsigned move = MOVES[m] | BUTTON_FIRE;
            int ticks = bot_survives(g, move, HOLDS[h]);
            if (ticks > best) best = ticks, bot->buttons = move;
        }
    return bot->buttons;
}

#endif
