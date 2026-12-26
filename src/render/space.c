#include "render/space.h"

#include "render/cry.h"

#include <math.h>

/* The nearest visible depth: a quarter unit, the original's resolution. */
static const float NEAR = 0.25f;
static const float FOCAL = 128;

bool space_low_detail;

int space_fade(float z, int range) {
    if (z >= range) return 0;
    return z <= 0 ? 255 : (int)((range - z) * 255 / range);
}

bool space_visible(float z) { return z >= NEAR; }
float space_scale(float z) { return FOCAL / z; }

Vec2 space_project(Vec3 p) {
    float s = FOCAL / p.z;
    return (Vec2){VIEW_W / 2 + p.x * s, VIEW_H / 2 + p.y * s};
}

static float sine(int angle) { return SINES[angle & 255] / 126.0f; } /* its peak */
static float cosine(int angle) { return sine(angle + 64); }

static Vec3 clip(Vec3 hidden, Vec3 shown) {
    float t = (NEAR - hidden.z) / (shown.z - hidden.z);
    return (Vec3){hidden.x + (shown.x - hidden.x) * t, hidden.y + (shown.y - hidden.y) * t, NEAR};
}

void space_line(Vec3 a, Vec3 b, uint8_t hue_a, uint8_t hue_b) {
    if (a.z < NEAR && b.z < NEAR) return;
    if (a.z < NEAR) a = clip(a, b);
    if (b.z < NEAR) b = clip(b, a);
    int fade_a = space_fade(a.z, LINE_RANGE), fade_b = space_fade(b.z, LINE_RANGE);
    if (!fade_a && !fade_b) return;
    batch_line(space_project(a), space_project(b), 1, cry(hue_a, fade_a), cry(hue_b, fade_b));
}

void space_model(const Model *model, Vec3 at, int angle, int pivot_x, int hue) {
    space_model_faint(model, at, angle, pivot_x, hue, 1);
}

static Color faint(Color c, float opacity) {
    return (Color){(uint8_t)(c.r * opacity), (uint8_t)(c.g * opacity), (uint8_t)(c.b * opacity),
                   (uint8_t)(c.a * opacity)};
}

void space_model_faint(const Model *model, Vec3 at, int angle, int pivot_x, int hue,
                       float opacity) {
    if (!space_visible(at.z)) return;
    Vec2 centre = space_project(at);
    /* Models are drawn at twice their size in the world. */
    float s = sine(angle) * space_scale(at.z) / 2, c = cosine(angle) * space_scale(at.z) / 2;
    for (int i = 0; i < model->face_count; i++) {
        const ModelFace *face = &model->faces[i];
        Vec2 p[3];
        Color color[3];
        for (int k = 0; k < 3; k++) {
            const int8_t *point = model->points[face->corners[k].point];
            float x = (float)(point[0] - pivot_x), y = (float)(point[1] - 9);
            p[k] = (Vec2){centre.x + x * c - y * s, centre.y + x * s + y * c};
            color[k] = cry(hue < 0 ? face->hue : (uint8_t)hue, face->corners[k].intensity);
            if (opacity < 1) color[k] = faint(color[k], opacity);
        }
        batch_triangle(p[0], p[1], p[2], color[0], color[1], color[2]);
    }
}

Vec3 space_turn(Vec3 p, Turn turn) {
    float s = sine(turn.xy), c = cosine(turn.xy);
    Vec3 q = {p.x * c - p.y * s, p.x * s + p.y * c, p.z};
    s = sine(turn.xz), c = cosine(turn.xz);
    q = (Vec3){q.x * c - q.z * s, q.y, q.x * s + q.z * c};
    s = sine(turn.yz), c = cosine(turn.yz);
    return (Vec3){q.x, q.y * c - q.z * s, q.y * s + q.z * c};
}

void space_wireframe(const Wireframe *wire, Vec3 centre, Vec3 at, Turn turn, float scale,
                     uint8_t hue) {
    Vec3 points[32];
    for (int i = 0; i < wire->point_count && i < 32; i++) {
        const uint8_t *p = wire->points[i];
        Vec3 q = space_turn((Vec3){p[0] - centre.x, p[1] - centre.y, p[2] - centre.z}, turn);
        points[i] = (Vec3){at.x + q.x * scale, at.y + q.y * scale, at.z + q.z * scale};
    }
    for (int i = 0; i < wire->edge_count; i++)
        space_line(points[wire->edges[i][0]], points[wire->edges[i][1]], hue, hue);
}

void space_dots(Vec3 at, int count, float radius, int phase, float size, Color color) {
    if (!space_visible(at.z)) return;
    Vec2 centre = space_project(at);
    float r = radius * space_scale(at.z) / 2;
    for (int i = 0; i < count; i++) {
        int angle = phase + i * 256 / count;
        batch_dot(centre.x + sine(angle) * r, centre.y + cosine(angle) * r, size, color);
    }
}

void space_sphere(Vec3 at, float radius, int turn, uint8_t hue, int light) {
    enum { POINTS = 64, SLICES = 16 };
    for (int slice = 0; slice < SLICES; slice++) {
        for (int i = 0; i < POINTS; i += space_low_detail ? 2 : 1) {
            int angle = i * 256 / POINTS;
            Vec3 p = space_turn((Vec3){sine(angle) * radius, cosine(angle) * radius, 0},
                                (Turn){0, slice * 8 + turn, 0});
            p = (Vec3){at.x + p.x, at.y + p.y, at.z + p.z};
            if (!space_visible(p.z)) continue;
            Vec2 q = space_project(p);
            batch_dot(q.x, q.y, 1, cry(hue, light - (int)p.z / 4));
        }
    }
}

void space_stars(int shape, float x, float y, Fixed z, int streaks, Fixed gap) {
    enum { STARS = 256 };
    static const uint32_t DEPTH = FIXED(512) - 1;
    int step_x = (shape + 1) * 2, step_y = step_x + (RANDOM_TABLE[step_x & 511] & 127) + 4;
    if (space_low_detail && streaks > 1) streaks = 1;
    for (int i = 0; i < STARS; i++) {
        int sx = SINES[i * step_x & 255], sy = SINES[(64 + i * step_y) & 255];
        uint8_t hue = (uint8_t)(((sx + 128) & 0xf0) | (sy + 128) >> 4);
        uint32_t star_z = (uint32_t)FIXED((STARS - 1 - i) * 2) - (uint32_t)z;
        for (int k = 0; k <= streaks; k++, star_z += (uint32_t)gap) {
            float depth = (float)(star_z & DEPTH) / 65536;
            if (!space_visible(depth)) continue;
            Vec2 p = space_project((Vec3){(float)sx - x, (float)sy - y, depth});
            batch_dot(p.x, p.y, 1, cry(hue, 255 - (int)depth / 2));
        }
    }
}
