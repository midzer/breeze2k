#include "render/hud.h"

#include "render/art.h"

#include <stdio.h>
#include <stdlib.h>

static const char *const MESSAGES[MESSAGE_COUNT][2] = {
    [MESSAGE_CAUGHT] = {"caught you!"},
    [MESSAGE_SHOT] = {"shot you!"},
    [MESSAGE_FRIED] = {"fried you!"},
    [MESSAGE_EAT_ELECTRIC] = {"eat electric", "death!"},
    [MESSAGE_AVOID_SPIKES] = {"avoid the spikes"},
    [MESSAGE_RECHARGE] = {"superzapper", "recharge"},
    [MESSAGE_COLLECT_POWERUPS] = {"collect powerups!"},
    [MESSAGE_PARTICLE_LASER] = {"particle laser!"},
    [MESSAGE_ZAPPO] = {"zappo!"},
    [MESSAGE_JUMP] = {"jump enabled!"},
    [MESSAGE_OUTSTANDING] = {"outstanding!"},
    [MESSAGE_AI_DROID] = {"a.i. droid!"},
    [MESSAGE_WICKED] = {"wicked!"},
    [MESSAGE_DUDE] = {"dude!"},
    [MESSAGE_WARP_ENABLED] = {"warp enabled"},
    [MESSAGE_1_MORE_FOR_WARP] = {"1 more for warp"},
    [MESSAGE_2_MORE_FOR_WARP] = {"2 more for warp"},
    [MESSAGE_OUTTA_HERE] = {"outta here!"},
    [MESSAGE_YES] = {"yes! yes! yes!"},
    [MESSAGE_SPEED_BOOST] = {"speed boost"},
};

/* `drawmsg`: letters sway, then stretch until gone. */
static void draw_message(const Game *g) {
    const Message *m = &g->message;
    if (!m->id) return;
    float sway = (float)(abs((int)(g->ticks * 2 & 255) - 127) - 63) / 64;
    TextStyle style = PLAIN_TEXT;
    style.stretch = m->height / 65536.0f;
    style.shear_x = sway;
    style.shear_y = -sway / 2;
    art_text_centred(&FONT_A, MESSAGES[m->id][0], 80, &style);
    if (!MESSAGES[m->id][1]) return;
    art_text_centred(&FONT_A, MESSAGES[m->id][1], 100, &style);
}

/* `showscore`, `setlives` */
static void draw_score(const Game *g) {
    enum { MARGIN = 12, DIGIT_WIDTH = 16, LIFE_STEP = 28, MAX_LIVES_SHOWN = 8 };
    float left = batch_view()->left + MARGIN;
    char digits[12];
    int length = g->score ? snprintf(digits, sizeof digits, "%u", (unsigned)g->score) : 0;
    for (int i = 0; i < length; i++) {
        Sprite s = {SHEET_BEASTY4, (uint16_t)(148 + (digits[i] - '0') * DIGIT_WIDTH), 89, 16, 19};
        art_sprite(s, left + 8 + i * DIGIT_WIDTH, 19, 1, 1, PLAIN_TEXT.tint);
    }
    static const Sprite LIFE = {SHEET_BEASTY4, 148, 111, 26, 17};
    for (int i = 0; i < g->lives && i < MAX_LIVES_SHOWN; i++)
        art_sprite(LIFE, left + 13 + i * LIFE_STEP, 40, 1, 1, PLAIN_TEXT.tint);
}

static void draw_flash(const Game *g) {
    if (!g->flash) return;
    const View *v = batch_view();
    uint8_t light = (uint8_t)(g->flash * 17);
    Vec2 p[4] = {
        {v->left, v->top}, {v->right, v->top}, {v->right, v->bottom}, {v->left, v->bottom}};
    Color c = {light, light, light, light};
    batch_quad(p, (Color[4]){c, c, c, c});
}

void hud_draw(const Game *g) {
    draw_message(g);
    draw_score(g);
    draw_flash(g);
}
