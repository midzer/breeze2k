#include "render/art.h"

#include "data/assets.h"
#include "render/cry.h"

#include <SDL.h>

enum {
    SHEET_WIDTH = 320,
    SHEET_HEIGHT = 200,
    COLUMNS = 3,
    ZOOM = 2, /* enlarging first keeps pixels crisp under bilinear filtering */
    ATLAS_WIDTH = 2048,
    ATLAS_HEIGHT = 1024,
};

const TextStyle PLAIN_TEXT = {1, 1, 0, 0, {255, 255, 255, 255}};

static void decode_sheet(uint8_t *atlas, int sheet, const Asset *asset) {
    int left = sheet % COLUMNS * SHEET_WIDTH * ZOOM, top = sheet / COLUMNS * SHEET_HEIGHT * ZOOM;
    int height = (int)asset->size / (SHEET_WIDTH * 2);
    for (int y = 0; y < height * ZOOM; y++) {
        const uint8_t *row = asset->data + y / ZOOM * SHEET_WIDTH * 2;
        Color *out = (Color *)atlas + (top + y) * ATLAS_WIDTH + left;
        for (int x = 0; x < SHEET_WIDTH * ZOOM; x++) {
            const uint8_t *pixel = row + x / ZOOM * 2;
            if (pixel[0] | pixel[1]) out[x] = cry(pixel[0], pixel[1]); /* 0 is transparent */
        }
    }
}

static const Asset *const SHEETS[SHEET_COUNT] = {&ASSET_beasty3, &ASSET_beasty4, &ASSET_beasty6,
                                                 &ASSET_beasty7, &ASSET_beasty8};

bool art_init(void) {
    uint8_t *atlas = SDL_calloc(ATLAS_WIDTH * ATLAS_HEIGHT, 4);
    if (!atlas) return false;
    for (int i = 0; i < SHEET_COUNT; i++) decode_sheet(atlas, i, SHEETS[i]);
    bool ok = batch_init(atlas, ATLAS_WIDTH, ATLAS_HEIGHT);
    SDL_free(atlas);
    return ok;
}

void art_quad(int sheet, const Vec2 p[4], float left, float top, float right, float bottom,
              Color tint) {
    float x = (float)(sheet % COLUMNS * SHEET_WIDTH), y = (float)(sheet / COLUMNS * SHEET_HEIGHT);
    batch_sprite(p, (x + left) * ZOOM, (y + top) * ZOOM, (x + right) * ZOOM, (y + bottom) * ZOOM,
                 tint);
}

/* Half a texel is left out all round, so neighbouring artwork cannot bleed in. */
static void draw_region(const Vec2 p[4], Sprite s, Color tint) {
    const float edge = 0.5f / ZOOM;
    art_quad(s.sheet, p, s.x + edge, s.y + edge, s.x + s.w - edge, s.y + s.h - edge, tint);
}

void art_sprite(Sprite s, float x, float y, float scale_x, float scale_y, Color tint) {
    float w = s.w * scale_x / 2, h = s.h * scale_y / 2;
    Vec2 p[4] = {{x - w, y - h}, {x + w, y - h}, {x + w, y + h}, {x - w, y + h}};
    draw_region(p, s, tint);
}

/* `rex`: the Jaguar enlarges a picture by moving its pixels apart without
 * enlarging them, so it dissolves into dots. */
void art_dissolve(Sprite s, float x, float y, float scale) {
    if (scale <= 1) {
        art_sprite(s, x, y, scale, scale, PLAIN_TEXT.tint);
        return;
    }
    const View *v = batch_view();
    /* Dots of whole window pixels stay equal in size while they move. */
    float size = SDL_max(1, SDL_floorf(v->scale + 0.5f)) / v->scale;
    x -= (s.w - 1) * scale / 2;
    y -= (s.h - 1) * scale / 2;
    int first_x = SDL_max(0, (int)((v->left - x) / scale));
    int first_y = SDL_max(0, (int)((v->top - y) / scale));
    for (int row = first_y; row < s.h && y + row * scale < v->bottom + size; row++) {
        const uint8_t *pixels = SHEETS[s.sheet]->data + ((s.y + row) * SHEET_WIDTH + s.x) * 2;
        float dot_y = SDL_floorf((y + row * scale - v->top) * v->scale) / v->scale + v->top;
        for (int column = first_x; column < s.w; column++) {
            const uint8_t *pixel = pixels + column * 2;
            float dot_x = x + column * scale;
            if (dot_x > v->right + size) break;
            if (!(pixel[0] | pixel[1])) continue;
            dot_x = SDL_floorf((dot_x - v->left) * v->scale) / v->scale + v->left;
            batch_dot(dot_x, dot_y, size, cry(pixel[0], pixel[1]));
        }
    }
}

enum { LETTER_GAP = 2 };

float art_text_width(const Font *font, const char *text, float scale) {
    size_t length = SDL_strlen(text);
    return length ? (length * (font->width + LETTER_GAP) - LETTER_GAP) * scale : 0;
}

/* `texter` stretches letters the same way: their rows part, one pixel high. */
static void draw_rows(Sprite s, float x, float y, const TextStyle *style) {
    const float edge = 0.5f / ZOOM;
    const View *v = batch_view();
    float w = s.w * style->scale / 2, half = style->scale / 2, slant_y = w * style->shear_y;
    for (int row = 0; row < s.h; row++) {
        float offset = (row + 0.5f - s.h / 2.0f) * style->scale * style->stretch;
        float cx = x + offset * style->shear_x, cy = y + offset, middle = s.y + row + 0.5f;
        if (cy < v->top - w || cy > v->bottom + w) continue;
        Vec2 p[4] = {{cx - w, cy - half - slant_y},
                     {cx + w, cy - half + slant_y},
                     {cx + w, cy + half + slant_y},
                     {cx - w, cy + half - slant_y}};
        art_quad(s.sheet, p, s.x + edge, middle, s.x + s.w - edge, middle, style->tint);
    }
}

void art_text(const Font *font, const char *text, float x, float y, const TextStyle *style) {
    float w = font->width * style->scale / 2, h = font->height * style->scale * style->stretch / 2;
    float slant_x = h * style->shear_x, slant_y = w * style->shear_y;
    for (x += w; *text; text++, x += (font->width + LETTER_GAP) * style->scale) {
        int glyph = *text - ' ';
        if (glyph <= 0 || glyph >= font->count) continue;
        Sprite s = {(uint8_t)font->sheet, font->glyphs[glyph][0], font->glyphs[glyph][1],
                    (uint16_t)font->width, (uint16_t)font->height};
        if (style->stretch > 1) {
            draw_rows(s, x, y, style);
            continue;
        }
        Vec2 p[4] = {{x - w - slant_x, y - h - slant_y},
                     {x + w - slant_x, y - h + slant_y},
                     {x + w + slant_x, y + h + slant_y},
                     {x - w + slant_x, y + h - slant_y}};
        draw_region(p, s, style->tint);
    }
}

void art_text_centred(const Font *font, const char *text, float y, const TextStyle *style) {
    art_text(font, text, (VIEW_W - art_text_width(font, text, style->scale)) / 2, y, style);
}
