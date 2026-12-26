/* Perspective drawing of the original's vector and polygon models. */
#ifndef BREEZE_SPACE_H
#define BREEZE_SPACE_H

#include "data/data.h"
#include "game/fixed.h"
#include "render/batch.h"

/* World units, as in game.h, but relative to the camera. */
typedef struct {
    float x, y, z;
} Vec3;

/* Depths at which lines and distant dots have faded to black. */
enum { LINE_RANGE = 325, DOT_RANGE = 650 };

/* For slow machines: fewer dots, and no filled web. Set before drawing. */
extern bool space_low_detail;

int space_fade(float z, int range); /* brightness at a depth, 0-255 */
bool space_visible(float z);
float space_scale(float z); /* view units per world unit */
Vec2 space_project(Vec3 p);

/* Clipped at the camera; colour fades with depth. */
void space_line(Vec3 a, Vec3 b, uint8_t hue_a, uint8_t hue_b);
/* Flat model facing the camera, turned about (pivot_x, 9) of its own space.
 * hue overrides that of the model if it is not negative. */
void space_model(const Model *model, Vec3 at, int angle, int pivot_x, int hue);
void space_model_faint(const Model *model, Vec3 at, int angle, int pivot_x, int hue, float opacity);

typedef struct {
    int xy, xz, yz; /* rotations, 256 steps per turn, in this order */
} Turn;
Vec3 space_turn(Vec3 p, Turn turn);
void space_wireframe(const Wireframe *wire, Vec3 centre, Vec3 at, Turn turn, float scale,
                     uint8_t hue);

/* `count` dots evenly around a circle of the given apparent world radius. */
void space_dots(Vec3 at, int count, float radius, int phase, float size, Color color);
/* `psphere`: sixteen rings of dots, `turn` spins them, darker with depth. */
void space_sphere(Vec3 at, float radius, int turn, uint8_t hue, int light);
/* `starfield1`, `siney`: 256 stars, flying by as `z` grows. Each has `streaks`
 * copies `gap` further away. */
void space_stars(int shape, float x, float y, Fixed z, int streaks, Fixed gap);

#endif
