#include "render/screens.h"

#include "render/art.h"
#include "render/cry.h"
#include "render/feedback.h"
#include "render/hud.h"
#include "render/space.h"
#include "render/warp.h"
#include "render/world.h"

#include <stdio.h>
#include <stdlib.h>

static const Color BRIGHT = {255, 255, 255, 255}, DIM = {170, 170, 170, 170};

static TextStyle text_style(Color tint) {
    TextStyle style = PLAIN_TEXT;
    style.tint = tint;
    return style;
}

static void write_text(const Font *font, const char *text, float x, float y, Color tint) {
    TextStyle style = text_style(tint);
    art_text(font, text, x, y, &style);
}

/* `sway` of the original's messages */
static void draw_heading(const Font *font, const char *text, float y, uint32_t ticks) {
    float sway = (float)(abs((int)(ticks & 255) - 127) - 63) / 200;
    TextStyle style = PLAIN_TEXT;
    style.shear_x = sway;
    style.shear_y = -sway / 2;
    art_text_centred(font, text, y, &style);
}

/* Menus ------------------------------------------------------------------ */

static const char *item_name(Item item) {
    switch (item) {
    case ITEM_START: return "start";
    case ITEM_WEB: return "web";
    case ITEM_PLAYER: return "player";
    case ITEM_DIFFICULTY: return "difficulty";
    case ITEM_EFFECTS: return "effects";
    case ITEM_MUSIC: return "music";
    case ITEM_DETAIL: return "detail";
    case ITEM_FULLSCREEN: return "fullscreen";
    case ITEM_QUIT: return "quit";
    case ITEM_RESUME: return "resume";
    case ITEM_RESTART: return "restart";
    case ITEM_EXIT: return "exit";
    }
    return "";
}

static void item_value(const Front *f, Item item, char *text, size_t size) {
    static const char *const DIFFICULTIES[DIFFICULTY_COUNT] = {"easy", "normal", "hard"};
    const Store *s = &f->store;
    text[0] = 0;
    switch (item) {
    case ITEM_WEB: snprintf(text, size, "%d", f->start_level + 1); break;
    case ITEM_PLAYER:
        snprintf(text, size, "%s", s->player < 0 ? "new" : s->keys[s->player].initials);
        break;
    case ITEM_DIFFICULTY: snprintf(text, size, "%s", DIFFICULTIES[s->difficulty]); break;
    case ITEM_EFFECTS: snprintf(text, size, "%d", s->effects); break;
    case ITEM_MUSIC: snprintf(text, size, "%d", s->music); break;
    case ITEM_DETAIL: snprintf(text, size, "%s", s->low_detail ? "low" : "full"); break;
    case ITEM_FULLSCREEN: snprintf(text, size, "%s", s->fullscreen ? "on" : "off"); break;
    default: break;
    }
}

static void draw_menu(const Front *f, float x, float y) {
    enum { LINE = 14, VALUE_X = 110 };
    Menu menu = front_menu(f);
    for (int i = 0; i < menu.count; i++, y += LINE) {
        char value[16];
        bool chosen = i == f->cursor;
        item_value(f, menu.items[i], value, sizeof value);
        write_text(&FONT_C, item_name(menu.items[i]), x, y, chosen ? BRIGHT : DIM);
        write_text(&FONT_C, value, x + VALUE_X, y, chosen ? BRIGHT : DIM);
        if (!chosen) continue;
        /* A pulsing arrow head in front of the line */
        Color c = cry(cry_cycle((int)f->ticks * 4), 255);
        batch_triangle((Vec2){x - 12, y - 4}, (Vec2){x - 5, y}, (Vec2){x - 12, y + 4}, c, c, c);
    }
}

static void draw_scores(const Store *s, float x, float y) {
    enum { LINE = 12 };
    write_text(&FONT_C, "high scores", x, y, BRIGHT);
    y += LINE + 4;
    for (int i = 0; i < SCORES_KEPT; i++, y += LINE) {
        char line[24];
        const ScoreEntry *e = &s->scores[s->difficulty][i];
        if (!e->score) continue;
        snprintf(line, sizeof line, "%-3.3s %8u", e->initials, (unsigned)e->score);
        write_text(&FONT_C, line, x, y, i ? DIM : BRIGHT);
    }
}

static void draw_welcome(const Front *f) {
    world_draw(&f->backdrop);
    draw_heading(&FONT_B, "breeze 2k", 34, f->ticks);
    draw_scores(&f->store, 24, 76);
    draw_menu(f, 200, 76);
    TextStyle faint = text_style(DIM);
    art_text_centred(&FONT_C, "arrows  space fire  x jump  c zap", 226, &faint);
}

static void draw_shade(uint8_t opacity) {
    const View *v = batch_view();
    Color c = {0, 0, 0, opacity};
    Vec2 p[4] = {
        {v->left, v->top}, {v->right, v->top}, {v->right, v->bottom}, {v->left, v->bottom}};
    batch_quad(p, (Color[4]){c, c, c, c});
}

static void draw_initials(const Front *f) {
    enum { SPACING = 44 };
    space_stars(f->game.level, 0, 0, (Fixed)(f->ticks * (uint32_t)FIXED(1)), 0, 0);
    draw_heading(&FONT_A, f->new_score ? "congratulations!" : "no high score", 50, f->ticks);
    TextStyle plain = PLAIN_TEXT;
    art_text_centred(&FONT_C, f->new_score ? "you got a high score!" : "but you got a key!", 78,
                     &plain);
    if (f->new_score && f->new_key) art_text_centred(&FONT_C, "and a key!", 92, &plain);
    for (int i = 0; i < INITIALS; i++) {
        char letter[2] = {f->initials[i], 0};
        float x = VIEW_W / 2 + (i - 1) * SPACING, left = x - FONT_B.width / 2.0f;
        bool current = i == f->letter;
        write_text(&FONT_B, letter, left, 132, current ? BRIGHT : DIM);
        Color c = current ? cry(cry_cycle((int)f->ticks * 4), 255) : cry(0x88, 80);
        batch_line((Vec2){x - 16, 154}, (Vec2){x + 16, 154}, 2, c, c);
    }
    TextStyle faint = text_style(DIM);
    art_text_centred(&FONT_C, "type, or use the arrows and fire", 196, &faint);
}

/* `gofeed`: the last picture swirls behind the words. */
static void draw_game_over(const Front *f) {
    static const Sprite GAME_OVER = {SHEET_BEASTY4, 148, 22, 146, 66};
    bool won = f->game.state == STATE_WON;
    int swing = (int)(f->ticks / 8 & 15) - 7;
    if (feedback_melt(f->game.ticks + f->ticks, (float)swing / 2, 0)) {
        world_draw(&f->game);
        feedback_capture();
    }
    if (won) {
        draw_heading(&FONT_A, "you beat the game!", 100, f->ticks);
        TextStyle plain = PLAIN_TEXT;
        art_text_centred(&FONT_C, "now have a nice cup of tea", 130, &plain);
    } else {
        art_sprite(GAME_OVER, VIEW_W / 2, VIEW_H / 2, 1.2f, 1.2f, BRIGHT);
    }
}

/* ------------------------------------------------------------------------- */

static void draw_game(const Game *g) {
    if (g->state == STATE_WARP) warp_draw(g);
    else world_draw(g);
    hud_draw(g);
}

static void draw_screen(const Front *f) {
    /* Only these keep dissolving a picture from frame to frame. */
    bool warps = f->game.state == STATE_WARP && f->screen != SCREEN_WELCOME;
    if (f->screen != SCREEN_GAME_OVER && !warps) feedback_melt_end();
    switch (f->screen) {
    case SCREEN_WELCOME: draw_welcome(f); break;
    case SCREEN_PLAYING: draw_game(&f->game); break;
    case SCREEN_PAUSED:
        draw_game(&f->game);
        draw_shade(170);
        draw_heading(&FONT_A, "paused", 70, f->ticks);
        draw_menu(f, 128, 110);
        break;
    case SCREEN_GAME_OVER: draw_game_over(f); break;
    case SCREEN_INITIALS: draw_initials(f); break;
    }
}

void screens_draw(const Front *f) {
    static bool leaving;
    space_low_detail = f->store.low_detail;
    if (!f->melt_ticks) {
        leaving = false;
        draw_screen(f);
        return;
    }
    if (!leaving) {
        draw_screen(f);
        feedback_melt_end();
    }
    if (feedback_melt((uint32_t)f->melt_ticks, 0.25f, 4)) feedback_capture();
    leaving = true;
}
