/* The bonus zones: `m7scr` (gates), `m7test2` (rings) and `_tunn` (tunnel). */
#include "game/game.h"

#include <stdlib.h>
#include <string.h>

enum {
    MELT_TICKS = 150,
    COLLAPSE_TICKS = TUNNEL_RADIUS + 1,
    GATE_REACH = 8,      /* how far off centre a gate still counts */
    TRACK_REACH = 32,    /* same for the track, 256 per turn */
    TRACK_ROW_AHEAD = 8, /* the row below the glider, counted from the oldest */
    SECTION_ROWS = 16,   /* rows per entry of TUNNELS */
    TUNNEL_SECTIONS = 64,
    PATTERN_TICKS = 800,
    WARP_BONUS_LEVELS = 4,
};

typedef struct {
    Fixed acceleration, friction, max_speed;
    Fixed low, high; /* equal: unlimited */
} Inertia;

static const Inertia STEER_X = {0x1000, 0x800, FIXED(2), 0, FIXED(320)};
static const Inertia STEER_Y = {0x8000, 0x2000, FIXED(8), FIXED(-320), FIXED(320)};

/* `inertcon` */
static void axis_tick(Axis *a, int direction, const Inertia *i) {
    if (!direction) {
        if (abs(a->velocity) <= i->friction) a->velocity = 0;
        else a->velocity -= a->velocity > 0 ? i->friction : -i->friction;
    } else if (i->low != i->high &&
               (direction < 0 ? a->position < i->low : a->position >= i->high)) {
        a->velocity = 0;
    } else if (a->velocity * direction < i->max_speed) {
        a->velocity += direction * i->acceleration;
    }
    a->position += a->velocity;
}

static int direction_of(unsigned buttons, unsigned back, unsigned forward) {
    return (buttons & forward ? 1 : 0) - (buttons & back ? 1 : 0);
}

int warp_x(const Warp *w) { return whole(w->x.position) - 160; }
int warp_y(const Warp *w) { return whole(w->y.position >> 3); }

static void enter(Warp *w, WarpPhase phase, int ticks) {
    w->phase = phase;
    w->timer = ticks;
}

/* `ofade` */
static void fade(Game *g, int ticks) {
    g->warp.spin = (game_random(g) & 7) - 3;
    enter(&g->warp, WARP_FADE, ticks);
}

static void win(Game *g, int ticks) {
    g->warp.won = true;
    game_sound(g, 21, 101, 0x160); /* `sayex` */
    game_sound(g, 21, 101, 0x162);
    enter(&g->warp, WARP_VICTORY, ticks);
}

/* Gates and rings -------------------------------------------------------- */

/* Difficulty changes the pace, and leaves the shape of the courses alone. */
static int at_tempo(const Warp *w, int speed) { return speed * w->tempo / 5; }

static void gates_start(Warp *w, int flown) {
    bool rings = w->zone == ZONE_RINGS;
    w->next = COURSES[flown & 7];
    w->speed = at_tempo(w, (rings ? 0xa000 : 0x8000) + (flown << 9 & 0xffff));
    w->x.position = FIXED(160);
    w->y = (Axis){FIXED(8), FIXED(8)};
    w->yes_sound = 27;
    w->yes_pitch = 0x200;
    w->rings_passed = 3;
    w->spin = 3;
    w->glow = FIXED(-1);
    w->bonus_age = -1;
}

/* `run_gate` */
static void gate_reached(Game *g, const Gate *gate) {
    Warp *w = &g->warp;
    int off_x = abs(warp_x(w) - gate->x), off_y = abs(warp_y(w) - gate->y);
    if (off_x >= GATE_REACH || off_y >= GATE_REACH) {
        w->spin = 1;
        enter(w, WARP_FADE, MELT_TICKS);
        return;
    }
    switch (gate->type) {
    case GATE_UP: w->y.velocity = FIXED(-8); break;
    case GATE_DOWN: w->y.velocity = FIXED(8); break;
    case GATE_BOOST:
        w->yes_pitch += 5;
        w->yes_sound ^= 1; /* 27 or 26 */
        w->speed += w->speed >> 3;
        if (w->zone == ZONE_GATES) game_message(g, MESSAGE_SPEED_BOOST);
        break;
    case GATE_END:
        w->spin = 0;
        enter(w, WARP_PASSED, MELT_TICKS);
        break;
    }
    game_sound(g, w->yes_sound, 100, w->yes_pitch);
    game_sound(g, w->yes_sound, 100, w->yes_pitch);
    int error = (off_x + off_y) >> 2;
    if (w->zone == ZONE_RINGS) {
        w->glow = FIXED(28);
        if (gate->type != GATE_END) w->spin = (++w->rings_passed & 7) - 3;
        game_score(g, 4 + error);
        return;
    }
    w->bonus = error < 2 ? 2 - error : 0;
    w->bonus_age = 0;
    w->bonus_x = gate->x + (game_random(g) & 1 ? 32 : -32);
    w->bonus_y = gate->y;
    game_score(g, 4 + w->bonus);
    game_sound(g, 8, 3, 0);
}

/* `cg` */
static void make_gates(Warp *w) {
    w->next_distance -= w->speed;
    if (w->next_distance >= 0) return;
    w->next_distance += FIXED(GATE_STEP);
    if (w->next->type == GATE_NONE || --w->next_delay >= 0 || w->gate_count == MAX_GATES) return;
    Gate *gate = &w->gates[w->gate_count++];
    *gate = warp_course_gate(w, 0);
    gate->z = FIXED(GATE_START_Z);
    w->next_delay = w->zone == ZONE_RINGS ? 8 : w->next->delay;
    w->gates_made++;
    w->next++;
}

Gate warp_course_gate(const Warp *w, int ahead) {
    bool rings = w->zone == ZONE_RINGS;
    int delay = w->next_delay > 0 ? w->next_delay : 0;
    for (int i = 0; i < ahead && w->next[i].type != GATE_NONE; i++)
        delay += (rings ? 8 : w->next[i].delay) + 1;
    const CourseGate *c = w->next;
    while (ahead > 0 && c->type != GATE_NONE) c++, ahead--;
    Fixed z = FIXED(GATE_START_Z) + w->next_distance + FIXED(GATE_STEP) * delay;
    int number = w->gates_made + (int)(c - w->next);
    return (Gate){(int8_t)(rings ? -c->x : c->x), c->y, c->type, 0, number % 3 == 2, z};
}

static void gates_tick(Game *g, unsigned buttons) {
    Warp *w = &g->warp;
    axis_tick(&w->x, direction_of(buttons, BUTTON_LEFT, BUTTON_RIGHT), &STEER_X);
    axis_tick(&w->y, direction_of(buttons, BUTTON_UP, BUTTON_DOWN), &STEER_Y);
    w->distance += w->speed;
    if (w->bonus_age >= 0 && ++w->bonus_age > 64) w->bonus_age = -1;
    for (int i = 0; i < w->gate_count; i++) {
        w->gates[i].z -= w->speed;
        w->gates[i].roll++;
    }
    if (w->gate_count && whole(w->gates[0].z) <= 2) {
        Gate gate = w->gates[0];
        memmove(w->gates, w->gates + 1, (size_t)--w->gate_count * sizeof gate);
        gate_reached(g, &gate);
    }
    make_gates(w);
    if (whole(w->glow) != -16) w->glow -= FIXED(0.75);
}

/* Tunnel ----------------------------------------------------------------- */

/* `_tunn`, `itunnel` */
static void tunnel_start(Warp *w, int flown) {
    w->track = TUNNELS[flown & 7];
    w->rows_per_tick = at_tempo(w, FIXED(1 + (flown >> 4 & 3)) / 2);
    w->radius = TUNNEL_RADIUS;
    w->tail = FIXED(3);
    w->pattern_timer = 300;
    for (int i = 0; i < TUNNEL_ROWS; i++) {
        w->rows[i][0] = (Band){(uint8_t)i, 32, 0xff, 0};
        w->rows[i][1] = (Band){(uint8_t)(i * 2), 48, 0xb0, 0};
        w->rows[i][TUNNEL_TRACK] = (Band){0xe2, 64, 0x8f, 0};
    }
    static const BandPattern PATTERNS[TUNNEL_BANDS] = {
        {{0x80, 0x40}, {0x16, 0x1c}, 0x2000, 0x100, 0x800, 0x60},
        {{0x50, 0x70}, {0x09, 0x0f}, 0x6000, 0x280, 0xc00, 0xc0},
        {{0x80, 0x40}, {0x16, 0x1c}, 0x2000, 0x100, 0x800, 0x60},
    };
    memcpy(w->patterns, PATTERNS, sizeof PATTERNS);
}

/* `run_pgens` */
static void patterns_tick(Game *g) {
    Warp *w = &g->warp;
    bool redraw = --w->pattern_timer < 0;
    if (redraw) w->pattern_timer = PATTERN_TICKS;
    for (int i = 0; i < TUNNEL_BANDS; i++) {
        BandPattern *p = &w->patterns[i];
        if (redraw) {
            p->drift[0] = (int16_t)(((game_random(g) & 15) + 1) * 4);
            p->drift[1] = (int16_t)(((game_random(g) & 7) + 1) * 4);
            p->span_step = (uint16_t)(game_random(g) * 2);
            p->dots_step = (uint16_t)((game_random(g) & 127) + 16);
        }
        for (int k = 0; k < 2; k++) {
            int next = p->colour[k] + p->drift[k];
            if (next < 0 || next > 0xfff) p->drift[k] = (int16_t)-p->drift[k];
            else p->colour[k] = (int16_t)next;
        }
        p->span = (uint16_t)(p->span + p->span_step);
        p->dots = (uint16_t)(p->dots + p->dots_step);
    }
}

static Band pattern_band(const BandPattern *p, int turn) {
    int dots = abs((p->dots >> 8 & 63) - 31) + 16;
    int hue = p->colour[0] >> 8 | (p->colour[1] >> 4 & 0xf0);
    return (Band){(uint8_t)(p->span >> 8), (uint8_t)dots, (uint8_t)hue, (uint8_t)turn};
}

/* Angle from the glider to the track at the row it is over. */
int warp_track_offset(const Warp *w) {
    const Band *track = &w->rows[(w->row + TRACK_ROW_AHEAD) % TUNNEL_ROWS][TUNNEL_TRACK];
    return (int8_t)(uint8_t)(track->turn - whole(w->roll.position));
}

static void follow_track(Game *g) {
    Warp *w = &g->warp;
    w->on_track = abs(warp_track_offset(w)) <= TRACK_REACH;
    if (!w->on_track) {
        w->tail -= FIXED(1);
        if (w->tail < 0) enter(w, WARP_COLLAPSE, COLLAPSE_TICKS);
        return;
    }
    Band *track = &w->rows[(w->row + TRACK_ROW_AHEAD) % TUNNEL_ROWS][TUNNEL_TRACK];
    track->hue = 0;
    track->span = 0xdc;
    track->dots = 32;
    game_score(g, 7 + (whole(w->tail) >> 3));
    if (w->tail + FIXED(0.5) < FIXED(TRAIL_MAX)) w->tail += FIXED(0.5);
}

/* `inst`: one more row at the far end. */
static void add_row(Game *g) {
    Warp *w = &g->warp;
    Band *row = w->rows[w->row % TUNNEL_ROWS];
    int place = (int)(w->row % SECTION_ROWS);
    bool won = w->phase == WARP_VICTORY;
    row[0] = pattern_band(&w->patterns[0], won ? 128 : 0);
    row[1] = pattern_band(&w->patterns[1], 0);
    if (won) {
        row[2] = pattern_band(&w->patterns[2], 0);
    } else {
        row[TUNNEL_TRACK] =
            (Band){0xe2, 64, place > 13 ? 0xf0 : 0x8f, (uint8_t)(w->track_phase >> 8)};
        if (place == SECTION_ROWS - 1) {
            w->rows_per_tick += at_tempo(w, 0x400);
            uint32_t section = w->row / SECTION_ROWS;
            w->track_turn = at_tempo(w, w->track[section] * 64);
            if (section == TUNNEL_SECTIONS - 1) win(g, 300);
        }
        if (w->phase == WARP_FLYING) follow_track(g);
    }
    w->row++;
}

static Fixed follow(Fixed from, Fixed to) {
    if (abs(to - from) < FIXED(0.25)) return to;
    return from + (from < to ? FIXED(0.25) : FIXED(-0.25));
}

static void tunnel_tick(Game *g, unsigned buttons) {
    Warp *w = &g->warp;
    /* The glider keeps pace with the difficulty, or some tracks could not be followed. */
    int tempo = w->tempo;
    Inertia steer = {0x1000 * tempo * tempo / 25, 0x100 * tempo * tempo / 25, FIXED(4) * tempo / 5,
                     0, 0};
    if (w->phase == WARP_VICTORY) w->roll = (Axis){w->roll.position + FIXED(6), 0};
    else axis_tick(&w->roll, direction_of(buttons, BUTTON_LEFT, BUTTON_RIGHT), &steer);
    w->roll.position &= FIXED(256) - 1;

    patterns_tick(g);
    w->track_phase = (uint16_t)(w->track_phase + w->track_turn);
    /* The original added whole rows per frame drawn, about 30 times a second.
     * Counting parts of rows spares the player a sudden doubling of the speed. */
    w->row_part += w->rows_per_tick;
    for (; w->row_part >= FIXED(1); w->row_part -= FIXED(1))
        if (w->phase != WARP_COLLAPSE) add_row(g);
    if (w->phase == WARP_VICTORY) w->tail = FIXED(TRAIL_MAX - 1);

    /* The view swings away from the glider, and the stars with it. */
    int angle = whole(w->roll.position);
    Fixed x = -SINES[angle] * FIXED(1) / 16, y = -SINES[(angle + 64) & 255] * FIXED(1) / 16;
    w->star_x += (uint32_t)x;
    w->star_y += (uint32_t)y;
    if (w->phase != WARP_FLYING) x = y = 0;
    w->view_x = follow(w->view_x, x);
    w->view_y = follow(w->view_y, y);
    w->trail_head = (w->trail_head + 1) % TRAIL_MAX;
    w->trail[w->trail_head] = (uint8_t)angle;
}

/* ------------------------------------------------------------------------ */

/* The kind of zone changes every 16 webs. */
void warp_start(Game *g) {
    static const uint8_t ZONES[4] = {ZONE_GATES, ZONE_TUNNEL, ZONE_RINGS, ZONE_TUNNEL};
    Warp *w = &g->warp;
    memset(w, 0, sizeof *w);
    w->zone = (Zone)ZONES[g->level >> 4 & 3];
    w->tempo = 4 + (int)g->difficulty;
    int flown = g->zones_flown[w->zone]++;
    if (w->zone == ZONE_TUNNEL) tunnel_start(w, flown);
    else gates_start(w, flown);
}

bool warp_tick(Game *g, unsigned buttons) {
    Warp *w = &g->warp;
    w->ticks++;
    if (w->phase == WARP_FLYING) {
        if (w->zone == ZONE_TUNNEL) tunnel_tick(g, buttons);
        else gates_tick(g, buttons);
        return true;
    }
    bool over = --w->timer < 0;
    switch (w->phase) {
    case WARP_FLYING: break;
    case WARP_PASSED:
        if (!over) break;
        win(g, 400);
        game_score(g, 11); /* 20000 */
        break;
    case WARP_COLLAPSE:
        w->radius = w->timer > 0 ? w->timer : 0;
        tunnel_tick(g, 0);
        if (over) fade(g, 30); /* little is left to see */
        break;
    case WARP_VICTORY:
        if (w->zone == ZONE_TUNNEL) tunnel_tick(g, 0);
        if (over) fade(g, MELT_TICKS);
        break;
    case WARP_FADE:
        /* `ffade`: the rotation settles. A failed flight keeps turning. */
        if (w->won && w->spin && w->timer % 4 == 0) w->spin += w->spin < 0 ? 1 : -1;
        if (over && w->won && g->level < WARP_LEVEL_LIMIT) g->level += WARP_BONUS_LEVELS;
        return !over;
    }
    return true;
}
