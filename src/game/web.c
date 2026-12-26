#include "game/game.h"

/* Web data places x = 8, y = 8 at the origin and is drawn four times as large. */
enum { WEB_CENTRE = 8, WEB_SCALE = 4 };

Lane web_lane(const Game *g, int lane) {
    const WebShape *w = g->web;
    const int8_t *a = w->points[lane];
    const int8_t *b = w->points[w->closed && lane == w->lanes - 1 ? 0 : lane + 1];
    Lane l;
    l.x0 = (a[0] - WEB_CENTRE) * WEB_SCALE;
    l.y0 = (a[1] - WEB_CENTRE) * WEB_SCALE;
    l.x1 = (b[0] - WEB_CENTRE) * WEB_SCALE;
    l.y1 = (b[1] - WEB_CENTRE) * WEB_SCALE;
    l.mid_x = l.x0 + (l.x1 - l.x0) / 2;
    l.mid_y = l.y0 + (l.y1 - l.y0) / 2;
    return l;
}

void web_place(const Game *g, Object *o) {
    Lane l = web_lane(g, o->lane);
    o->x = FIXED(l.mid_x);
    o->y = FIXED(l.mid_y);
    o->roll = g->web->angles[o->lane];
}

int web_neighbour(const Game *g, int lane, int direction) {
    int next = lane + direction, lanes = g->web->lanes;
    if (next >= 0 && next < lanes) return next;
    if (!g->web->closed) return -1;
    return next < 0 ? lanes - 1 : 0;
}

int web_direction(const Game *g, int from, int to) {
    int left = from - to; /* distance going left without wrapping */
    if (!g->web->closed) return left > 0 ? -1 : 1;
    int half = g->web->lanes / 2;
    if (left > 0) return left < half ? -1 : 1;
    return -left < half ? 1 : -1;
}
