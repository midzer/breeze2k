/* The object pool: one list, newest first. The order matters, because objects
 * share the shot timer and the random table, and update in list order. */
#include "game/game.h"

#include <string.h>

void objects_clear(Game *g) {
    memset(g->objects, 0, sizeof g->objects);
    for (int i = 0; i < MAX_OBJECTS; i++) g->objects[i].prev = g->objects[i].next = -2;
    for (int i = 0; i < MAX_BULLETS; i++) g->bullets[i] = -1;
    for (int i = 0; i < WEB_MAX_LANES; i++) g->spikes[i] = -1;
    g->first_object = g->claw = -1;
    g->bullet_cursor = 0;
}

int object_index(const Game *g, const Object *o) { return (int)(o - g->objects); }

Object *object_add(Game *g) {
    for (int i = 0; i < MAX_OBJECTS; i++) {
        Object *o = &g->objects[i];
        if (o->next != -2) continue; /* -2 marks a free entry */
        memset(o, 0, sizeof *o);
        o->prev = -1;
        o->next = (int8_t)g->first_object;
        if (g->first_object >= 0) g->objects[g->first_object].prev = (int8_t)i;
        g->first_object = i;
        return o;
    }
    return NULL;
}

static void unlink_object(Game *g, Object *o) {
    if (o->prev >= 0) g->objects[o->prev].next = o->next;
    else g->first_object = o->next;
    if (o->next >= 0) g->objects[o->next].prev = o->prev;
    memset(o, 0, sizeof *o);
    o->prev = o->next = -2;
}

/* `changex`: turns a killed enemy into a power-up or an explosion. */
static void explode(Game *g, Object *o) {
    o->exploding = false;
    if (!g->bolt && --g->kills_to_powerup < 0) { /* zapped enemies never count */
        g->kills_to_powerup = g->powerup_interval;
        powerup_add_from(g, o);
    } else if (!g->bolt && o->timer2) {
        effect_sphere(o);
    } else {
        effect_ring(o);
    }
}

/* The original did this while drawing, after every object had moved. */
void objects_settle(Game *g) {
    for (int i = g->first_object, next; i >= 0; i = next) {
        Object *o = &g->objects[i];
        next = o->next;
        if (o->removal) {
            if (o->removal == FREE_ENEMY) g->enemy_slots++;
            if (o->removal == FREE_ENEMY_SHOT) g->enemy_shots++, g->enemy_slots++;
            if (o->removal == FREE_BULLET) o->droid_owned ? g->droid_shots++ : g->player_shots++;
            unlink_object(g, o);
        } else if (o->exploding) {
            explode(g, o);
        }
    }
}
