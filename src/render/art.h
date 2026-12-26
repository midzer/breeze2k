/* The original bitmap artwork: sprites and text. */
#ifndef BREEZE_ART_H
#define BREEZE_ART_H

#include "data/data.h"
#include "render/batch.h"

typedef struct {
    uint8_t sheet;
    uint16_t x, y, w, h;
} Sprite;

bool art_init(void); /* decodes the sheets and starts the batch with them */
void art_sprite(Sprite s, float x, float y, float scale_x, float scale_y, Color tint); /* centred */
void art_dissolve(Sprite s, float x, float y, float scale); /* spreads into dots above 1 */
/* Any part of a sheet on four corners, clockwise from the top left. */
void art_quad(int sheet, const Vec2 p[4], float left, float top, float right, float bottom,
              Color tint);

typedef struct {
    float scale;            /* of the letters and their spacing */
    float stretch;          /* extra vertical scale */
    float shear_x, shear_y; /* slant of each letter, in pixels per pixel */
    Color tint;
} TextStyle;
extern const TextStyle PLAIN_TEXT;

float art_text_width(const Font *font, const char *text, float scale);
/* y is the middle of the line. Text is written in lower case; the artwork has
 * capitals only. */
void art_text(const Font *font, const char *text, float x, float y, const TextStyle *style);
void art_text_centred(const Font *font, const char *text, float y, const TextStyle *style);

#endif
