#include "render/warp.h"

#include "render/art.h"
#include "render/cry.h"
#include "render/feedback.h"
#include "render/space.h"

#include <math.h>
#include <stdlib.h>

/* Ground of the gate flight ----------------------------------------------- */

enum { GROUND_WIDTH = 320, GROUND_HEIGHT = 128 }; /* beasty6, mirrored lengthwise */

typedef struct {
    float y, left, right; /* on screen */
    float along;          /* place in the picture, growing with distance */
    float light;
} GroundRow;

/* `mode7`: depth is the camera's height over the row's distance from the
 * horizon, and one unit of it covers 16 of the world. */
static GroundRow ground_row(const Warp *w, float height, float row, int side) {
    float depth = height / row;
    int ripple = SINES[((int)(depth * 32) + (int)w->ticks) & 255] + 128;
    float scale = 0.25f - ripple * 8 / 65536.0f, across = w->x.position / 65536.0f;
    return (GroundRow){VIEW_H / 2 + side * row, VIEW_W / 2 - across / (scale * depth),
                       VIEW_W / 2 + (GROUND_WIDTH - across) / (scale * depth),
                       w->distance / 65536.0f + depth * 16, 1 - depth / 20};
}

static float picture_row(float along, int tile) {
    float row = along - (float)tile * GROUND_HEIGHT;
    row = tile & 1 ? row : GROUND_HEIGHT - row;
    return row < 0.5f ? 0.5f : row > GROUND_HEIGHT - 0.5f ? GROUND_HEIGHT - 0.5f : row;
}

static void draw_ground_strip(const GroundRow *far, const GroundRow *near, int tile) {
    Vec2 p[4] = {
        {far->left, far->y}, {far->right, far->y}, {near->right, near->y}, {near->left, near->y}};
    uint8_t light = (uint8_t)(255 * far->light);
    art_quad(SHEET_BEASTY6, p, 0.5f, picture_row(far->along, tile), GROUND_WIDTH - 0.5f,
             picture_row(near->along, tile), (Color){light, light, light, 255});
}

static void draw_ground(const Warp *w) {
    enum { MAX_DEPTH = 20 };
    int side = w->y.position < 0 ? 1 : -1;
    float height = fabsf(w->y.position / 65536.0f);
    if (height < 1) return;
    const View *view = batch_view();
    float edge = side > 0 ? view->bottom - VIEW_H / 2 : VIEW_H / 2 - view->top;
    float row = height / MAX_DEPTH;
    GroundRow far = ground_row(w, height, row, side);
    while (row < edge) {
        row = floorf(row) + 1;
        GroundRow near = ground_row(w, height, row, side);
        int far_tile = (int)(far.along / GROUND_HEIGHT),
            near_tile = (int)(near.along / GROUND_HEIGHT);
        if (far_tile == near_tile + 1) { /* split where the picture turns round */
            float t = (far_tile * GROUND_HEIGHT - near.along) / (far.along - near.along);
            GroundRow turn = {near.y + (far.y - near.y) * t, near.left + (far.left - near.left) * t,
                              near.right + (far.right - near.right) * t,
                              (float)(far_tile * GROUND_HEIGHT), near.light};
            draw_ground_strip(&far, &turn, far_tile);
            draw_ground_strip(&turn, &near, near_tile);
        } else {
            draw_ground_strip(&far, &near, near_tile);
        }
        far = near;
    }
}

/* Gates ------------------------------------------------------------------- */

static Vec3 gate_place(const Warp *w, const Gate *gate) {
    return (Vec3){gate->x + 160 - w->x.position / 65536.0f, gate->y - w->y.position / 524288.0f,
                  gate->z / 65536.0f};
}

/* `icondraws` */
static void draw_icon(const Gate *gate, Vec3 at, float opacity) {
    static const int8_t ICONS[] = {[GATE_UP] = MODEL_ARR,
                                   [GATE_DOWN] = MODEL_ARR,
                                   [GATE_BOOST] = MODEL_DCHEV,
                                   [GATE_END] = MODEL_EPYR};
    if (gate->type == GATE_PLAIN || gate->type == GATE_NONE) return;
    space_model_faint(&MODELS[ICONS[gate->type]], at, gate->type == GATE_DOWN ? 128 : 0, 9, -1,
                      opacity);
}

/* The next three gates are solid, three more fade in with distance. */
static void draw_gates(const Warp *w) {
    enum { SOLID = 3, SHOWN = 6 };
    Gate gates[SHOWN + 1];
    int count = 0;
    for (int i = 0; i <= SHOWN; i++) {
        Gate gate = i < w->gate_count ? w->gates[i] : warp_course_gate(w, i - w->gate_count);
        if (gate.type == GATE_NONE) break;
        gates[count++] = gate;
    }
    int camera_y = warp_y(w);
    float near = count > SOLID ? (float)gates[SOLID - 1].z : 0;
    float far = count > SHOWN ? (float)gates[SHOWN].z : near + (SHOWN - SOLID + 1) * FIXED(108.0f);
    for (int i = count - 1; i >= 0; i--) {
        if (i >= SHOWN) continue;
        const Gate *gate = &gates[i];
        float opacity = i < SOLID ? 1 : (far - gate->z) / (far - near);
        bool hidden = (gate->y < 0) != (camera_y < 0); /* behind the ground */
        Vec3 at = gate_place(w, gate);
        if (hidden || opacity <= 0 || !space_visible(at.z)) continue;
        draw_icon(gate, at, opacity);
        int id = gate->alternate ? MODEL_G2 : MODEL_G1;
        /* Turns with depth, so gates still to come join without a jerk. */
        int angle = (GATE_START_Z - whole(gate->z)) * 2;
        for (int k = 0; k < 8; k++)
            space_model_faint(&MODELS[id], at, angle + k * 32, 18, -1, opacity);
    }
}

static void draw_points(const Warp *w) {
    static const Sprite POINTS[3] = {{SHEET_BEASTY3, 0, 110, 45, 44},
                                     {SHEET_BEASTY3, 46, 110, 44, 44},
                                     {SHEET_BEASTY3, 90, 110, 45, 44}};
    if (w->bonus_age < 0) return;
    Vec2 p = space_project(
        (Vec3){(float)(w->bonus_x - warp_x(w)), (float)(w->bonus_y - warp_y(w)), GATE_START_Z + 2});
    float scale = (2 + w->bonus_age) * space_scale(GATE_START_Z + 2) / 4;
    art_dissolve(POINTS[w->bonus], p.x, p.y, scale);
}

static void draw_gate_flight(const Game *g) {
    static const Sprite CROSS_HAIR = {SHEET_BEASTY4, 250, 110, 40, 39};
    const Warp *w = &g->warp;
    space_stars(g->level, 0, 0, (Fixed)(w->ticks * (uint32_t)FIXED(3)), 5, FIXED(26));
    draw_ground(w);
    draw_gates(w);
    draw_points(w);
    art_sprite(CROSS_HAIR, VIEW_W / 2, VIEW_H / 2, 1, 1, PLAIN_TEXT.tint);
}

/* Rings ------------------------------------------------------------------- */

/* `m7test`, `psphere`, `pring`: only what is new; the rest is feedback. */
static void draw_rings(const Warp *w) {
    int ticks = (int)w->ticks, pulse = abs((ticks & 127) - 63);
    space_sphere((Vec3){0, 0, 64}, (pulse + 4) * 0.24f, ticks, cry_cycle(ticks) & 0xf0, pulse + 16);
    for (int i = w->gate_count - 1; i >= 0; i--) {
        Vec3 at = gate_place(w, &w->gates[i]);
        if (!space_visible(at.z)) continue;
        draw_icon(&w->gates[i], at, 1);
        space_dots(at, 128, 19, 0, 2, cry(cry_cycle(ticks * 2) & 15, space_fade(at.z, LINE_RANGE)));
    }
}

/* Tunnel ------------------------------------------------------------------ */

static float sine(int angle) { return SINES[angle & 255] / 126.0f; }

/* `starplane`: sixteen layers of stars from a shift register. */
static void draw_star_planes(const Warp *w) {
    enum { PLANES = 16, STARS = 32, SIZE = 512 };
    const View *view = batch_view();
    int star_x = (int)(w->star_x >> 16), star_y = (int)(w->star_y >> 16);
    for (int plane = 0; plane < PLANES; plane++) {
        int x = PLANES - plane, y = 84;
        int shift_x = star_x * (plane + 1) >> 5, shift_y = star_y * (plane + 1) >> 5;
        Color color = cry(cry_cycle(star_y + (PLANES - 1 - plane) * 4), 0x70 + plane * 8);
        for (int i = 0; i < STARS; i++) {
            x = x >> 1 ^ (x & 1 ? 0x110 : 0);
            y = y >> 1 ^ (y & 1 ? 0xb8 : 0);
            float left = (float)((x + shift_x) & (SIZE - 1)),
                  top = (float)((y + shift_y) & (SIZE - 1));
            /* The pattern repeats to fill windows of any shape. */
            for (float sy = top - SIZE; sy < view->bottom; sy += SIZE)
                for (float sx = left - SIZE; sx < view->right; sx += SIZE)
                    if (sx > view->left && sy > view->top) batch_dot(sx, sy, 1, color);
        }
    }
}

/* `starseg` */
static void draw_tunnel_wall(const Warp *w) {
    const View *view = batch_view();
    float part = w->row_part / 65536.0f;
    for (int i = 1; i <= TUNNEL_ROWS; i++) {
        float zoom = 512 / (550 - 8 * (i + part)), radius = w->radius * zoom * 0.5f;
        float x = VIEW_W / 2 + w->view_x / 65536.0f * zoom,
              y = VIEW_H / 2 + w->view_y / 65536.0f * zoom;
        const Band *bands = w->rows[(w->row + TUNNEL_ROWS - (uint32_t)i) % TUNNEL_ROWS];
        for (int k = 0; k < TUNNEL_BANDS; k++) {
            int span = SINES[bands[k].span] + 128, dots = (bands[k].dots + 1) >> space_low_detail;
            Color color = cry(bands[k].hue, 64 + 3 * i);
            for (int d = 0; d < dots; d++) {
                float angle = (bands[k].turn + span * ((float)d / dots - 0.5f)) * 6.2831853f / 256;
                float dx = x + sinf(angle) * radius, dy = y + cosf(angle) * radius;
                if (dx > view->left && dx < view->right && dy > view->top && dy < view->bottom)
                    batch_dot(dx, dy, 1, color);
            }
        }
    }
}

/* `voo`: a shape made of dots. */
static void draw_dot_shape(const int8_t (*points)[3], int count, Vec3 at, int angle, float scale,
                           float size, uint8_t hue) {
    float s = sine(angle) * scale / 8, c = sine(angle + 64) * scale / 8;
    for (int i = 0; i < count; i++) {
        Vec3 p = {at.x + points[i][0] * c + points[i][1] * s,
                  at.y - points[i][0] * s + points[i][1] * c, at.z + points[i][2] * scale / 4};
        if (!space_visible(p.z)) continue;
        Vec2 q = space_project(p);
        batch_dot(q.x, q.y, size, cry(hue, 255 - (int)p.z));
    }
}

/* The glider and the trail that shows how long it can stay off the track. */
static void draw_glider(const Warp *w) {
    if (w->tail < 0) return;
    int length = whole(w->tail), ticks = (int)w->ticks;
    if (length >= TRAIL_MAX) length = TRAIL_MAX - 1;
    if (length >= ticks) length = ticks - 1;
    for (int i = length; i >= 0; i--) {
        int roll = w->trail[(w->trail_head + TRAIL_MAX - i) % TRAIL_MAX];
        Vec3 at = {sine(roll) * 7.9f, sine(roll + 64) * 7.9f, (float)(Z_RIM - i)};
        if (i == 0)
            draw_dot_shape(GLIDER, 9, at, RANDOM_TABLE[ticks & 511] & 31,
                           (float)((RANDOM_TABLE[(ticks + 7) & 511] & 7) + 1), 2, 0x88);
        else
            draw_dot_shape(w->phase == WARP_VICTORY ? GLIDER_VICTORY : GLIDER_TRAIL, 10, at, -roll,
                           3, 1.5f, cry_cycle(ticks - i * 8));
    }
}

/* ------------------------------------------------------------------------- */

/* `bobo`, `warpytxt` */
static void draw_congratulation(const Game *g) {
    const Warp *w = &g->warp;
    /* Includes "20,000" below, which only gates and rings award. */
    Sprite excellent = {SHEET_BEASTY3, 137, 110, 178, w->zone == ZONE_TUNNEL ? 42 : 68};
    float scale = 1.2f + 0.3f * sine((int)w->ticks);
    art_sprite(excellent, VIEW_W / 2 + 12 * sine((int)w->ticks + 64), 140, scale, scale,
               PLAIN_TEXT.tint);
    if (g->level < WARP_LEVEL_LIMIT) art_text_centred(&FONT_A, "warp 5 levels!", 75, &PLAIN_TEXT);
}

/* `versiondraw`: a glowing pyramid. */
static void draw_pyramid(const Warp *w) {
    int ticks = (int)w->ticks;
    float swing = 32 * sine(ticks);
    Vec2 top = {VIEW_W / 2, 80}, left = {VIEW_W / 2 - 32, 160}, right = {VIEW_W / 2 + 32, 160};
    Vec2 front = {VIEW_W / 2 + swing, 168};
    Color a = cry(cry_cycle(ticks * 4), 255), b = cry(cry_cycle(ticks * 6 + 85), 200);
    Color c = cry(cry_cycle(ticks * 5 + 170), 200);
    batch_triangle(top, left, front, a, b, c);
    batch_triangle(top, front, right, a, c, b);
}

static const float LIGHT = 1 / 255.0f;

/* Everything that ends up in the feedback image. */
static void draw_scene(const Game *g, int ticks) {
    const Warp *w = &g->warp;
    bool passed = w->phase == WARP_VICTORY || w->won;
    float steps = ticks / 2.0f; /* the original drew about 30 frames a second */
    if (w->zone == ZONE_TUNNEL) {
        draw_star_planes(w);
        draw_tunnel_wall(w);
        draw_glider(w);
    } else if (passed) {
        int turn = abs((int)(w->ticks / 4 & 127) - 63) - 31;
        feedback_draw(powf(1.05f, steps), powf(1.05f, steps), turn * steps, -8 * LIGHT * steps);
        draw_pyramid(w);
    } else if (w->zone == ZONE_RINGS) {
        feedback_draw(powf(1.09f, steps), powf(1.07f, steps), w->spin * steps,
                      w->glow / 65536.0f * LIGHT * steps);
        draw_rings(w);
    } else {
        draw_gate_flight(g);
    }
}

static void draw_captions(const Game *g) {
    enum { HINT_TICKS = 200 };
    const Warp *w = &g->warp;
    if (w->phase == WARP_VICTORY || w->won) draw_congratulation(g);
    else if (w->zone == ZONE_TUNNEL && w->phase == WARP_FLYING && w->ticks < HINT_TICKS)
        art_text_centred(&FONT_C, "stay on the green track", 180, &PLAIN_TEXT);
}

void warp_draw(const Game *g) {
    static uint32_t drawn; /* the tick that is in the feedback image */
    const Warp *w = &g->warp;
    int ticks = (int)(g->ticks - drawn);
    if (ticks < 0 || ticks > 4) ticks = 1;
    drawn = g->ticks;

    if (w->phase == WARP_PASSED || w->phase == WARP_FADE) {
        if (feedback_melt(g->ticks, w->spin / 4.0f, 2)) {
            draw_scene(g, ticks);
            draw_captions(g);
            feedback_capture();
        }
        return;
    }
    feedback_melt_end();
    bool feeds_back = w->zone != ZONE_TUNNEL && (w->won || w->zone == ZONE_RINGS);
    /* Between two ticks the feedback image is simply shown again. */
    if (feeds_back && !ticks) feedback_draw(1, 1, 0, 0);
    else draw_scene(g, ticks);
    if (feeds_back && ticks) feedback_capture();
    draw_captions(g);
}
