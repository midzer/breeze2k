/* State of the bonus zones between webs; part of Game. See warp.c.
 *
 * Gates and rings: fly a cross-hair through a course of gates. Tunnel: roll
 * along its wall to stay on the green track. */
#ifndef BREEZE_WARP_H
#define BREEZE_WARP_H

#include "data/data.h"
#include "game/fixed.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum { ZONE_GATES, ZONE_TUNNEL, ZONE_RINGS, ZONE_COUNT } Zone;

typedef enum {
    WARP_FLYING,
    WARP_PASSED,   /* the last gate: the view melts */
    WARP_COLLAPSE, /* the tunnel closes in after a failure */
    WARP_VICTORY,
    WARP_FADE, /* the view melts, then the next web follows */
} WarpPhase;

typedef struct {
    Fixed position, velocity;
} Axis;

typedef struct {
    int8_t x, y;
    uint8_t type; /* GateType */
    uint8_t roll;
    bool alternate; /* every third gate has other colours */
    Fixed z;
} Gate;

enum {
    MAX_GATES = 8, /* alive at once; at most six are */
    GATE_START_Z = 255,
    GATE_STEP = 12, /* unit of CourseGate.delay */
    TUNNEL_ROWS = 64,
    TUNNEL_BANDS = 3,
    TUNNEL_TRACK = 2, /* the band that is the green track */
    TUNNEL_RADIUS = 32,
    TRAIL_MAX = 32,
    WARP_LEVEL_LIMIT = 90, /* from here on, winning skips no levels */
};

/* An arc of dots on the tunnel wall. */
typedef struct {
    uint8_t span; /* angle whose sine gives the length of the arc */
    uint8_t dots;
    uint8_t hue;
    uint8_t turn; /* the middle of the arc */
} Band;

/* `pgens`: wanders through colours and arcs for the walls. */
typedef struct {
    int16_t colour[2], drift[2];
    uint16_t span, span_step, dots, dots_step;
} BandPattern;

typedef struct {
    Zone zone;
    WarpPhase phase;
    uint32_t ticks;
    int tempo; /* fifths of the original speed */
    int timer; /* ticks left in every phase but WARP_FLYING */
    bool won;
    int spin; /* rotation of the feedback image per step, 256 per turn */

    /* Gates and rings */
    Axis x, y;
    Fixed speed, distance; /* `grndvel`, `grnd` */
    Gate gates[MAX_GATES]; /* nearest first */
    int gate_count;
    const CourseGate *next;
    int next_delay;      /* `cg_tim` */
    Fixed next_distance; /* `cg_cnt` */
    int gates_made;
    int yes_sound, yes_pitch;
    int rings_passed; /* `rocnt` */
    Fixed glow;       /* `delta_i`: change of the feedback image's brightness */
    int bonus_age;    /* ticks since `bonus` points appeared at bonus_x, bonus_y; or -1 */
    int bonus, bonus_x, bonus_y;

    /* Tunnel */
    Axis roll;
    Fixed view_x, view_y;
    uint32_t star_x, star_y; /* 16.16, wrapping */
    const int8_t *track;
    Fixed rows_per_tick, row_part; /* `pongyv` */
    uint32_t row;                  /* rows made so far */
    int track_turn;
    uint16_t track_phase;
    bool on_track;
    int radius;
    Fixed tail;               /* length of the glider's trail; staying off the track uses it up */
    uint8_t trail[TRAIL_MAX]; /* rolls, latest at trail_head */
    int trail_head;
    Band rows[TUNNEL_ROWS][TUNNEL_BANDS];
    BandPattern patterns[TUNNEL_BANDS];
    int pattern_timer;
} Warp;

#endif
