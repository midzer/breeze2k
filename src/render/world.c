#include "render/world.h"

#include "render/art.h"
#include "render/cry.h"
#include "render/space.h"

#include <stdlib.h>

static float units(Fixed f) { return f / 65536.0f; }

static Vec3 from_camera(const Game *g, Fixed x, Fixed y, Fixed z) {
    return (Vec3){units(x - g->view_x), units(y - g->view_y), units(z - g->view_z)};
}

/* Enemies move on between their ticks. */
static Vec3 place(const Game *g, const Object *o) {
    return from_camera(g, o->x, o->y, o->z + o->last_step / 5 * g->enemy_part);
}

/* Stars and web -------------------------------------------------------- */

/* Every level has its own figure of stars. */
static void draw_stars(const Game *g) {
    space_stars(g->level == 31 ? 163 : g->level, units(g->view_x), units(g->view_y),
                g->view_z + g->star_z, g->star_streaks, g->star_streak_gap);
}

/* `web3d`: brightness waves run around the lane surfaces. */
static void draw_web_surfaces(const Game *g) {
    float front = units(g->web_z - g->view_z) - 80, back = front + 160;
    if (space_low_detail || !g->web_glow || g->web_hue == 1 || !space_visible(front)) return;
    float x0 = units(g->view_x), y0 = units(g->view_y);
    int lanes = g->web->lanes;
    for (int i = 0; i < lanes; i++) {
        Lane l = web_lane(g, i);
        int wave = SINES[(g->web->hues[(i + lanes - 1) % lanes] + g->ticks + 64) & 255] + 128;
        int light = (wave / 2 + 64) * g->web_glow >> 8;
        Color near = cry(g->web->hues[i], light), far = cry(g->web->hues[i], light / 4);
        Vec2 p[4] = {
            space_project((Vec3){l.x0 - x0, l.y0 - y0, front}),
            space_project((Vec3){l.x1 - x0, l.y1 - y0, front}),
            space_project((Vec3){l.x1 - x0, l.y1 - y0, back}),
            space_project((Vec3){l.x0 - x0, l.y0 - y0, back}),
        };
        batch_quad(p, (Color[4]){near, near, far, far});
    }
}

static void draw_web_lines(const Game *g) {
    Turn turn = {0, g->web_pitch, g->web_yaw};
    Vec3 centre = from_camera(g, 0, 0, g->web_z);
    Vec3 front[WEB_MAX_LANES + 1], back[WEB_MAX_LANES + 1];
    int lanes = g->web->lanes;
    for (int i = 0; i <= lanes; i++) {
        Lane l = web_lane(g, i < lanes ? i : lanes - 1);
        float x = (float)(i < lanes ? l.x0 : l.x1), y = (float)(i < lanes ? l.y0 : l.y1);
        Vec3 a = space_turn((Vec3){x, y, -80}, turn), b = space_turn((Vec3){x, y, 80}, turn);
        front[i] = (Vec3){centre.x + a.x, centre.y + a.y, centre.z + a.z};
        back[i] = (Vec3){centre.x + b.x, centre.y + b.y, centre.z + b.z};
    }
    /* `swebpsych`: rainbow lines on some webs, and everywhere for extra lives. */
    bool rainbow = g->web_hue == 1 || g->rainbow_ticks;
    int cycle = (int)g->ticks * (g->rainbow_ticks ? 8 : 2);
    for (int i = 0; i <= lanes; i++) {
        uint8_t hue[3];
        for (int k = 0; k < 3; k++) hue[k] = rainbow ? cry_cycle(cycle += 2) : g->web_hue;
        if (i < lanes) {
            space_line(back[i], back[i + 1], hue[0], hue[0]);
            space_line(front[i], front[i + 1], hue[1], hue[1]);
        }
        if (i < lanes || !g->web->closed) space_line(front[i], back[i], hue[2], hue[2]);
    }
}

/* Lines and particles --------------------------------------------------- */

static const Vec3 WIRE_CENTRE = {9, 9, 1};

/* `draw_z`: a stack of copies trailing off in depth and colour. */
static void draw_stack(const Object *o, Vec3 at, const Wireframe *wire, Vec3 centre, float scale,
                       int hue_step) {
    Turn turn = {o->roll, o->pitch, o->yaw};
    uint8_t hue = o->hue;
    for (int i = 0; i < 4; i++) {
        space_wireframe(wire, centre, at, turn, scale, hue);
        at.z += o->depth_gap / 256.0f;
        hue = (uint8_t)(hue + hue_step);
        if (!o->depth_gap) return;
    }
}

/* `fline`: 32 segments with every joint shaken. */
static void draw_lightning(Vec3 a, Vec3 b, uint8_t hue, uint32_t seed) {
    enum { SEGMENTS = 32 };
    uint32_t random = seed * 2654435761u | 1;
    Vec3 from = a;
    for (int i = 1; i <= SEGMENTS; i++) {
        float t = (float)i / SEGMENTS, shake[2] = {0, 0};
        for (int k = 0; k < 2 && i < SEGMENTS; k++) {
            random = random * 1664525 + 1013904223u;
            shake[k] = (float)(random >> 24) / 64 - 2;
        }
        Vec3 to = {a.x + (b.x - a.x) * t + shake[0], a.y + (b.y - a.y) * t + shake[1],
                   a.z + (b.z - a.z) * t};
        space_line(from, to, hue, hue);
        from = to;
    }
}

/* `drawsphere` */
static void draw_sphere(const Game *g, const Object *o, Vec3 at) {
    uint8_t hue = (uint8_t)(o->hue | ((255 - whole(o->size) / 4) & 15));
    space_sphere(at, units(o->size), (int)g->ticks, hue, 255 - whole(o->size));
}

/* `draw_prex` */
static void draw_ring(const Game *g, const Object *o, Vec3 at) {
    for (int i = 0; i < 3; i++, at.z -= 4) {
        int radius = o->timer << i;
        space_dots(at, 16 - 2 * i, (float)radius, (int)g->ticks, 1,
                   cry(cry_cycle(radius), 255 - radius));
    }
}

/* `opupring`, `pupring` */
static void draw_powerup(const Game *g, const Object *o, Vec3 at) {
    int ticks = (int)g->ticks;
    if (o->mode == POWERUP_FORMING) {
        space_dots(at, 20, o->timer, ticks, 2, cry(cry_cycle(ticks), space_fade(at.z, LINE_RANGE)));
        for (int i = 0; i < 4; i++) {
            int radius = (300 - o->timer) >> i;
            space_dots(at, 24, (float)radius, 0, 1, cry(cry_cycle(o->timer), 255 - radius));
        }
        return;
    }
    if (o->mode == POWERUP_WAITING) space_model(&MODELS[MODEL_PWRLASER], at, whole(o->z), 9, -1);
    for (int i = 0; i < 4; i++, at.z -= 8)
        space_dots(at, 12, o->timer2, ticks, 2,
                   cry(cry_cycle((int)at.z), space_fade(at.z, LINE_RANGE)));
}

/* Bitmaps in the world --------------------------------------------------- */

static void draw_bitmap(Sprite s, Vec3 at, float scale) {
    if (!space_visible(at.z)) return;
    Vec2 p = space_project(at);
    scale *= space_scale(at.z);
    art_dissolve(s, p.x, p.y, scale);
}

static void draw_reward(const Object *o, Vec3 at) {
    static const Sprite EXCELLENT = {SHEET_BEASTY3, 137, 110, 178, 42};
    static const Sprite POINTS_2000 = {SHEET_BEASTY7, 4, 84, 197, 65};
    static const Sprite UP = {SHEET_BEASTY4, 148, 0, 50, 21}, ONE = {SHEET_BEASTY4, 198, 0, 15, 21};
    float age = (float)(150 - o->timer);
    if (o->look != LOOK_ONE_UP) {
        draw_bitmap(o->look == LOOK_2000 ? POINTS_2000 : EXCELLENT, at, age / 16);
        return;
    }
    draw_bitmap(UP, at, age / 16);
    Vec3 one = {at.x, at.y - 8, at.z + age / 4};
    for (int i = 0; i < 6; i++, one.z -= age / 4) draw_bitmap(ONE, one, age / 32);
}

/* Models ---------------------------------------------------------------- */

static void draw_fan(int id, Vec3 at, int angle, int pivot, int count, int step) {
    for (int i = 0; i < count; i++) space_model(&MODELS[id], at, angle + i * step, pivot, -1);
}

static void draw_beast(const Object *o, Vec3 at, int pivot) {
    static const uint8_t PARTS[3] = {MODEL_HORNM1, MODEL_HORNM2, MODEL_HORNM3};
    int angle = o->mode == FLIPPER_FLIP ? o->roll * 2 : o->roll;
    for (int i = 0; i <= o->armour; i++) space_model(&MODELS[PARTS[i]], at, angle, pivot, -1);
}

static void draw_fuseball(Vec3 at, int angle, int shapes) {
    for (int i = 0; i < 5; i++) {
        int hue = FUSEBALL_HUES[4 - i];
        bool first = RANDOM_TABLE[(shapes + 1 + i) & 255] & 1;
        if (shapes < 0 || !first) space_model(&MODELS[MODEL_FBPIECE2], at, angle, 9, hue);
        if (shapes < 0 || first) space_model(&MODELS[MODEL_FBPIECE1], at, angle, 9, hue);
        angle += 51;
    }
}

/* `solids`: everything drawn as filled shapes, sorted by depth. */
static bool is_solid(const Object *o) {
    switch (o->look) {
    case LOOK_NONE:
    case LOOK_LASER:
    case LOOK_SPIKE:
    case LOOK_SPIKER:
    case LOOK_CLAW:
    case LOOK_CLAW_REZ:
    case LOOK_ZAPPED:
    case LOOK_DROID:
    case LOOK_SPHERE:
    case LOOK_RING:
    case LOOK_BONUS:
    case LOOK_EXCELLENT:
    case LOOK_2000:
    case LOOK_ONE_UP: return false;
    default: return true;
    }
}

static void draw_solid(const Game *g, const Object *o) {
    static const Sprite SHOT = {SHEET_BEASTY3, 10, 182, 7, 7},
                        BALL = {SHEET_BEASTY4, 215, 115, 15, 15};
    static const Sprite DROID_SHOT = {SHEET_BEASTY3, 0, 182, 9, 9};
    Vec3 at = place(g, o);
    int angle = o->roll, pivot = 9 - o->pivot, ticks = (int)g->ticks;
    int pulsar = MODEL_SPULS6 - PULSAR_CYCLE[g->pulse_phase];
    switch (o->look) {
    case LOOK_BULLET: draw_bitmap(SHOT, at, 0.25f); break;
    case LOOK_DROID_SHOT: draw_bitmap(DROID_SHOT, at, 0.25f); break;
    case LOOK_REFLECTED_SHOT: draw_bitmap(BALL, at, 0.5f); break;
    case LOOK_FLIPPER: space_model(&MODELS[MODEL_S_FLIPPER], at, angle, pivot, -1); break;
    case LOOK_SUPER_FLIPPER: space_model(&MODELS[MODEL_S_FLIP1], at, angle, pivot, -1); break;
    case LOOK_SPIRAL_FLIPPER: space_model(&MODELS[MODEL_S_FLIP2], at, angle, pivot, -1); break;
    case LOOK_BEAST: draw_beast(o, at, pivot); break;
    case LOOK_FLIP_TANKER:
        space_model(&MODELS[MODEL_S_FLIPTANK2], at, angle + ticks * 4, 9, cry_cycle(ticks * 4));
        break;
    case LOOK_FUSE_TANKER: draw_fuseball(at, angle + ticks, -1); break;
    case LOOK_PULSAR_TANKER: draw_fan(pulsar, at, angle + ticks, 9, 2, 128); break;
    case LOOK_FUSEBALL: draw_fuseball(at, angle, ticks / 4 & 255); break;
    case LOOK_PULSAR: space_model(&MODELS[pulsar], at, angle, pivot, -1); break;
    case LOOK_ENEMY_SHOT: draw_fan(MODEL_CHEVRON, at, angle, 9, 3, 85); break;
    case LOOK_SPLASH: draw_fan(MODEL_XBIT, at, angle, o->timer, 3, 85); break;
    case LOOK_MIRROR: space_model(&MODELS[MODEL_MIRR], at, angle, 9, -1); break;
    case LOOK_HORN2: space_model(&MODELS[MODEL_HORNM2], at, angle, 9, -1); break;
    case LOOK_HORN3: space_model(&MODELS[MODEL_HORNM3], at, angle, 9, -1); break;
    case LOOK_ADROID:
        if (o->mode == ADROID_ZAP) {
            Vec3 back = {at.x, at.y, Z_BACK - units(g->view_z)};
            draw_lightning(back, at, (uint8_t)(0x80 | (ticks & 15)), g->ticks);
        }
        space_model(&MODELS[MODEL_ADROID], at, angle, 9, -1);
        break;
    case LOOK_POWERUP: draw_powerup(g, o, at); break;
    }
}

/* `draw_vex` */
static void draw_flat(const Game *g, const Object *o) {
    static const Vec3 CUBE_CENTRE = {2, 2, 2};
    Vec3 at = place(g, o);
    Object droid;
    int claw_shape = o->lane_part >> 13;
    switch (o->look) {
    case LOOK_LASER:
        space_dots(at, 4, 8, whole(o->z), 2,
                   cry(cry_cycle(whole(o->z)), space_fade(at.z, LINE_RANGE)));
        break;
    case LOOK_SPIKE: {
        Vec3 tip = {at.x, at.y, at.z - units(o->size)};
        space_line(at, tip, o->hue, o->hue);
        break;
    }
    case LOOK_SPIKER:
        space_wireframe(&WIREFRAMES[WIRE_SPIKER], WIRE_CENTRE, at, (Turn){o->roll, 0, 0}, 0.5f,
                        o->hue);
        break;
    case LOOK_CLAW: space_model(&MODELS[MODEL_SCLAW0 + claw_shape], at, o->roll, 9, -1); break;
    case LOOK_CLAW_REZ:
        draw_stack(o, at, &WIREFRAMES[WIRE_CLAW1 + claw_shape], WIRE_CENTRE, 0.5f, -1);
        break;
    case LOOK_ZAPPED: draw_stack(o, at, &WIREFRAMES[WIRE_ZAP], WIRE_CENTRE, 0.5f, -17); break;
    case LOOK_DROID:
        droid = *o;
        droid.hue = cry_cycle((int)g->ticks);
        draw_stack(&droid, at, &WIREFRAMES[WIRE_CUBE], CUBE_CENTRE, 2, -1);
        break;
    case LOOK_SPHERE: draw_sphere(g, o, at); break;
    case LOOK_RING: draw_ring(g, o, at); break;
    case LOOK_BONUS: {
        static const Sprite POINTS[3] = {{SHEET_BEASTY3, 0, 110, 45, 44},
                                         {SHEET_BEASTY3, 46, 110, 44, 44},
                                         {SHEET_BEASTY3, 90, 110, 45, 44}};
        draw_bitmap(POINTS[o->timer], at, units(o->size) / 4);
        break;
    }
    case LOOK_EXCELLENT:
    case LOOK_2000:
    case LOOK_ONE_UP: draw_reward(o, at); break;
    }
}

/* `draw_pel`: enemies still beyond the web. */
static void draw_distant(const Game *g, const Object *o) {
    uint8_t hue = APPROACH_HUES[2];
    switch (o->kind) {
    case KIND_TANKER: hue = APPROACH_HUES[5]; break;
    case KIND_FUSEBALL: hue = APPROACH_HUES[9]; break;
    case KIND_PULSAR: hue = APPROACH_HUES[11]; break;
    case KIND_MIRROR: hue = APPROACH_HUES[36]; break;
    case KIND_ADROID: hue = APPROACH_HUES[39]; break;
    }
    Vec3 at = place(g, o);
    if (!space_visible(at.z)) return;
    Vec2 p = space_project(at);
    batch_dot(p.x, p.y, 2, cry(hue, space_fade(at.z, DOT_RANGE)));
}

static int farthest_first(const void *a, const void *b) {
    const Object *p = *(const Object *const *)a, *q = *(const Object *const *)b;
    if (p->z != q->z) return p->z < q->z ? 1 : -1;
    return p < q ? -1 : 1; /* qsort is not stable */
}

static void draw_objects(const Game *g) {
    const Object *solids[MAX_OBJECTS];
    int count = 0;
    for (int i = g->first_object; i >= 0; i = g->objects[i].next) {
        const Object *o = &g->objects[i];
        if (o->approaching) draw_distant(g, o);
        else if (is_solid(o)) solids[count++] = o;
        else draw_flat(g, o);
    }
    qsort(solids, (size_t)count, sizeof solids[0], farthest_first);
    for (int i = 0; i < count; i++) draw_solid(g, solids[i]);
}

void world_draw(const Game *g) {
    draw_stars(g);
    if (g->web_visible) {
        draw_web_surfaces(g);
        draw_web_lines(g);
    }
    draw_objects(g);
    if (g->bolt) {
        const Object *claw = &g->objects[g->claw];
        draw_lightning(from_camera(g, g->bolt_x, g->bolt_y, g->bolt_z), place(g, claw),
                       cry_cycle((int)g->ticks), g->ticks);
    }
}
