/* Batched 2D drawing in the original game's 384x240 coordinates.
 *
 * The caller projects geometry itself and draws back to front, as the original
 * did, so there is no depth buffer. One shader, one blend state and one shared
 * texture cover nearly everything, which keeps a frame to a few draw calls.
 *
 * The y axis points down. The 384x240 area is centred and scaled to fit; wider
 * or taller windows see beyond it (see batch_view). */
#ifndef BREEZE_BATCH_H
#define BREEZE_BATCH_H

#include <stdbool.h>
#include <stdint.h>

enum { VIEW_W = 384, VIEW_H = 240 };

/* Colours are premultiplied: a = 0 with non-zero rgb adds light. */
typedef struct {
    uint8_t r, g, b, a;
} Color;

typedef struct {
    float x, y;
} Vec2;

typedef struct {
    float left, top, right, bottom; /* visible area, in view coordinates */
    float scale;                    /* window pixels per view unit */
    int width, height;              /* of the window, in pixels */
} View;

static inline Color rgb(uint8_t r, uint8_t g, uint8_t b) { return (Color){r, g, b, 255}; }

/* The atlas is RGBA, premultiplied. Its top right 64x64 pixels are overwritten
 * for the batch's own use. */
bool batch_init(uint8_t *atlas, int width, int height);
void batch_shutdown(void);

/* Starts a frame covering a window of the given size in pixels. */
void batch_begin(int width, int height);
void batch_end(void);
/* For drawing by other means in between: sends what is queued, and afterwards
 * restores the OpenGL state. */
void batch_flush(void);
void batch_resume(void);
const View *batch_view(void);

void batch_triangle(Vec2 a, Vec2 b, Vec2 c, Color ca, Color cb, Color cc);
void batch_quad(const Vec2 p[4], const Color c[4]);
/* Part of the atlas, in its pixels. Corners run clockwise from the top left. */
void batch_sprite(const Vec2 p[4], float left, float top, float right, float bottom, Color c);
/* Filled square centred on (x, y). */
void batch_dot(float x, float y, float size, Color c);
/* Smooth-edged line. `width` is in view units, and never drawn thinner than
 * about one window pixel. */
void batch_line(Vec2 a, Vec2 b, float width, Color ca, Color cb);

typedef struct {
    int draws, vertices;
} BatchStats;
BatchStats batch_stats(void); /* totals for the last completed frame */

#endif
