/* The Tempest 2000 simulation.
 *
 * Pure integer logic at 60 ticks per second: no rendering, input devices,
 * audio or allocation, and all state lives in one Game, so equal inputs always
 * give equal results. Comments name the original routines in yak.s.
 *
 * Space: x runs right, y down, z away from the player, in 16.16 fixed point.
 * The web spans Z_RIM to Z_BACK. Angles are bytes, 256 per turn. */
#ifndef BREEZE_GAME_H
#define BREEZE_GAME_H

#include "data/data.h"
#include "game/fixed.h"
#include "game/warp.h"

#include <stdbool.h>
#include <stdint.h>

enum {
    Z_WEB = 110, /* `webz`, the centre of the web */
    Z_RIM = Z_WEB - 80,
    Z_BACK = Z_WEB + 80,
    MAX_OBJECTS = 64,
    MAX_BULLETS = 16,
    MAX_SOUNDS = 16,
    LEVELS = 99, /* the counter reaches 99 before level 100 could start */
};

/* Tempo of enemies and bonus zones; also one enemy shot and two enemies fewer
 * or more at once. Normal is the original. From tempest2032. */
typedef enum { EASY, NORMAL, HARD, DIFFICULTY_COUNT } Difficulty;

/* Buttons held this tick. */
enum {
    BUTTON_LEFT = 1,
    BUTTON_RIGHT = 2,
    BUTTON_FIRE = 4,
    BUTTON_JUMP = 8,
    BUTTON_ZAP = 16,
    BUTTON_UP = 32,
    BUTTON_DOWN = 64,
};

/* What an object does each tick (`run_vex`). */
typedef enum {
    KIND_IDLE,
    KIND_BULLET,
    KIND_FLIPPER, /* all flipper types and Beasts; see `breed` */
    KIND_DEAD_BULLET,
    KIND_TANKER,
    KIND_SPIKE,
    KIND_SPIKER,
    KIND_ENEMY_SHOT,
    KIND_FUSEBALL,
    KIND_PULSAR,
    KIND_CLAW,
    KIND_CLAW_REZ,
    KIND_CLAW_ZOOM1,
    KIND_CLAW_ZOOM2,
    KIND_DROID,
    KIND_SPHERE, /* particle sphere left by tankers */
    KIND_SPARK,  /* pulsar electricity running along the rim */
    KIND_RING,   /* ring explosion */
    KIND_POWERUP,
    KIND_SPLASH, /* bullet hitting a spike */
    KIND_BONUS,  /* 250/500/750 */
    KIND_MIRROR,
    KIND_REFLECTED_SHOT,
    KIND_HORN, /* thrown by a Beast */
    KIND_ADROID,
    KIND_REWARD, /* EXCELLENT, 2000, 1UP */
} Kind;

/* How an object appears. The simulation only sets it. */
typedef enum {
    LOOK_NONE,
    LOOK_BULLET,
    LOOK_LASER,
    LOOK_FLIPPER,
    LOOK_SUPER_FLIPPER,
    LOOK_SPIRAL_FLIPPER,
    LOOK_BEAST,
    LOOK_FLIP_TANKER,
    LOOK_FUSE_TANKER,
    LOOK_PULSAR_TANKER,
    LOOK_SPIKE,
    LOOK_SPIKER,
    LOOK_ENEMY_SHOT,
    LOOK_FUSEBALL,
    LOOK_PULSAR,
    LOOK_CLAW,
    LOOK_CLAW_REZ, /* also the wireframe claw of the level exit */
    LOOK_ZAPPED,
    LOOK_DROID,
    LOOK_DROID_SHOT,
    LOOK_SPHERE,
    LOOK_RING,
    LOOK_POWERUP,
    LOOK_SPLASH,
    LOOK_BONUS,
    LOOK_MIRROR,
    LOOK_REFLECTED_SHOT,
    LOOK_HORN2,
    LOOK_HORN3,
    LOOK_ADROID,
    LOOK_EXCELLENT,
    LOOK_2000,
    LOOK_ONE_UP,
} Look;

/* Which budget an object returns to when removed; see objects_settle. */
typedef enum { KEEP, FREE_ENEMY, FREE_ENEMY_SHOT, FREE_BULLET, FREE_NOTHING } Removal;

/* Object.mode, where the renderer or other files need to know it */
typedef enum { FLIPPER_CLIMB, FLIPPER_FLIP, FLIPPER_WAIT } FlipperMode;
typedef enum { ADROID_CHOOSE, ADROID_MOVE, ADROID_ZAP, ADROID_CLIMB } AdroidMode;
typedef enum { POWERUP_FORMING, POWERUP_WAITING, POWERUP_TAKEN } PowerupMode;
typedef enum {
    BREED_NORMAL,
    BREED_SUPER = 2, /* flips twice as fast */
    BREED_SPIRAL,    /* flips while climbing, away from the player */
    BREED_SPIRAL_LANDED,
    BREED_BEAST,
} Breed;

typedef struct Object {
    int8_t prev, next; /* newest first; -1 ends the list */
    uint8_t kind, look, removal;
    int8_t threat;    /* 1 enemy, 0 neutral, -1 vulnerable claw */
    bool approaching; /* still a point of light beyond the web */
    bool exploding;   /* killed this tick; objects_settle picks the effect */
    Fixed x, y, z;
    Fixed vx, vy, vz;
    Fixed last_step; /* enemies: how far z just moved; see enemy_part */
    int16_t lane;
    uint16_t lane_part; /* claw position within its lane */
    uint8_t roll, pitch, yaw, hue;
    int8_t slot; /* bullets: index into Game.bullets. Spikes: their lane */

    int16_t mode;  /* per kind, such as FlipperMode */
    int16_t timer; /* countdown or animation phase */
    int16_t timer2;
    int16_t reload;    /* value `timer` restarts from */
    Fixed size;        /* effects: scale. Spikes: length */
    int16_t depth_gap; /* z distance between the copies of a drawn stack */

    /* Flippers */
    uint8_t breed;
    int8_t pivot; /* 9 or -9 while turning about a lane edge, else 0 */
    int8_t flip_step;
    uint8_t flip_target;
    int16_t from_lane; /* lane being left, or a negative note below */
    int8_t pause, pause_reload;
    int8_t armour, hops;

    int8_t direction, steps; /* sideways movers */
    int16_t to_lane;
    int16_t target; /* spikers: object index of the spike being built */
    bool armoured;  /* spikes only the laser can trim */
    bool droid_owned;
} Object;

enum { FROM_NOWHERE = -1, TURNS_INTO_PULSAR = -2 }; /* from_lane */

typedef enum {
    STATE_WEB_ARRIVES, /* rotate_web */
    STATE_PLAY,        /* moveclaw */
    STATE_ZOOM_WEB,    /* zoom1: down the web */
    STATE_ZOOM_SPACE,  /* zoom2: beyond it */
    STATE_WARP,        /* a bonus zone; see warp.c */
    STATE_NEXT_WEB,    /* zoom3 */
    STATE_CAPTURED,    /* take_me_to_your_leader */
    STATE_PULL_BACK,   /* snatch_it_away */
    STATE_ZAPPED,      /* zap_player */
    STATE_GAME_OVER,
    STATE_WON,
} State;

typedef enum {
    MESSAGE_NONE,
    MESSAGE_CAUGHT,
    MESSAGE_SHOT,
    MESSAGE_FRIED,
    MESSAGE_EAT_ELECTRIC,
    MESSAGE_AVOID_SPIKES,
    MESSAGE_RECHARGE,
    MESSAGE_COLLECT_POWERUPS,
    MESSAGE_PARTICLE_LASER,
    MESSAGE_ZAPPO,
    MESSAGE_JUMP,
    MESSAGE_OUTSTANDING,
    MESSAGE_AI_DROID,
    MESSAGE_WICKED,
    MESSAGE_DUDE,
    MESSAGE_WARP_ENABLED,
    MESSAGE_1_MORE_FOR_WARP,
    MESSAGE_2_MORE_FOR_WARP,
    MESSAGE_OUTTA_HERE,
    MESSAGE_YES,
    MESSAGE_SPEED_BOOST,
    MESSAGE_COUNT
} MessageId;

typedef struct {
    MessageId id;
    int hold, stretch; /* ticks left standing still, then stretching */
    Fixed height;      /* vertical scale */
} Message;

typedef struct {
    uint8_t id; /* sample number */
    int16_t priority;
    int16_t pitch; /* 0 plays at the sample's own pitch */
} Sound;

/* Sustained sounds whose pitch the game steers. */
typedef enum { ENGINE_OFF, ENGINE_ZOOM, ENGINE_YES, ENGINE_CAPTURE } Engine;

typedef struct {
    /* Objects */
    Object objects[MAX_OBJECTS];
    int first_object;
    int claw;                    /* object index */
    int8_t bullets[MAX_BULLETS]; /* object index, or -1 */
    int bullet_cursor, bullet_slots;
    int spikes[WEB_MAX_LANES]; /* object index per lane, or -1 */

    /* Budgets, all counting down below zero as in the original */
    int enemy_slots;   /* `afree` */
    int enemy_reserve; /* `noclog`: slots new waves must leave free */
    int player_shots, droid_shots, enemy_shots, spiker_slots;

    /* Session */
    Difficulty difficulty;
    int enemy_part;  /* fifths of an enemy tick that have passed since the last */
    int enemy_steps; /* enemy ticks to run in this tick: 0, 1 or 2 */
    State state;
    uint32_t ticks;
    int level; /* from 0 */
    int lives; /* spares; negative ends the game */
    uint32_t score;
    int warp_tokens_needed;      /* 2, 1, 0, then -1: warp ready */
    int zones_flown[ZONE_COUNT]; /* `bolev1`-`bolev3`: picks courses, raises speeds */
    Warp warp;
    int random; /* `ranptr` */

    /* Level */
    const WebShape *web;
    Fixed web_z;
    uint8_t web_pitch, web_yaw, web_hue;
    bool web_visible;
    int web_glow, web_glow_target; /* brightness of the surfaces, 0-248 */
    int rainbow_ticks;             /* `holiday` */
    struct {
        int interval, timer, kind;
    } spawns[WAVE_MAX_SPAWNS];
    int spawn_count, enemies_left; /* minus one, as in the original */
    enum { WAVE_RUNNING, WAVE_SPAWNED, WAVE_LEAVING } wave;
    Fixed flipper_speed, tanker_speed, spiker_speed, fuseball_speed, shot_speed;
    int flip_rate, flip_pause, fuse_cross_delay;
    int super_chance, spiral_chance, wave_super_chance; /* in 256ths */
    int pulse_timer, pulse_reload, pulse_phase;
    bool pulse_sounded;
    int enemy_fire_timer;
    int nearest_enemy_lane;

    /* Superzapper */
    int zaps_left; /* 1, 0, then -1 */
    bool zapping, zap_all;
    enum { ZAP_IDLE, ZAP_READY, ZAP_HIT } zap_tick;
    bool bolt; /* lightning from the claw to (bolt_x, bolt_y, bolt_z) */
    Fixed bolt_x, bolt_y, bolt_z;

    /* Power-ups */
    int kills_to_powerup, powerup_interval, powerups_taken;
    bool laser, jump_enabled;
    int early_droid; /* `dnt`: 1 promised, -1 delivered */
    Fixed jump_speed;
    int droid_fire_timer;
    bool skipping; /* `outah`: left the level early */

    /* Camera and level change */
    Fixed view_x, view_y, view_z, view_x_target, view_y_target;
    Fixed star_z;
    Fixed zoom_speed, zoom_distance, claw_dash;
    int star_streaks;
    Fixed star_streak_gap;
    int warp_sound_delay;
    int flash; /* white flash, 15 fading to 0 */
    int captor;

    Message message;
    Engine engine;
    int engine_pitch;
    Sound sounds[MAX_SOUNDS]; /* started this tick */
    int sound_count;
} Game;

/* game.c */
void game_start(Game *g, int level, Difficulty difficulty);
void game_start_warp(Game *g, int level,
                     Difficulty difficulty); /* in the bonus zone before that level */
void game_tick(Game *g, unsigned buttons);
void game_sound(Game *g, int id, int priority, int pitch);
void game_message(Game *g, MessageId id);
void game_score(Game *g, int entry); /* entry in SCORES */
void game_begin_exit(Game *g);
void game_capture(Game *g, Object *captor);
void game_pull_back(Game *g);
int game_random(Game *g); /* 0-255 */
int game_random_below(Game *g, int limit);

/* web.c: geometry of the current web */
typedef struct {
    int x0, y0, x1, y1, mid_x, mid_y; /* lane edges and centre */
} Lane;
Lane web_lane(const Game *g, int lane);
void web_place(const Game *g, Object *o); /* centres o on its lane, flat on the surface */
/* Neighbouring lane, or -1 beyond the end of an open web. */
int web_neighbour(const Game *g, int lane, int direction);
/* Direction (-1, 1) of the short way from one lane to another. */
int web_direction(const Game *g, int from, int to);

/* objects.c */
void objects_clear(Game *g);
Object *object_add(Game *g); /* zeroed and newest; NULL when full */
int object_index(const Game *g, const Object *o);
void objects_settle(Game *g); /* removes and transforms after each tick */

/* player.c */
void claw_add(Game *g);
void claw_tick(Game *g, Object *o, unsigned buttons);
void claw_rez_tick(Game *g, Object *o, unsigned buttons);
void claw_zoom1_tick(Game *g, Object *o, unsigned buttons);
void claw_zoom2_tick(Game *g, Object *o);
void claw_zap(Game *g); /* hit by a shot or electricity */
void droid_add(Game *g);
void droid_tick(Game *g, Object *o);
void bullet_tick(Game *g, Object *o);
void bullet_remove_from_slot(Game *g, Object *bullet);
void bullet_splash(Game *g, Object *bullet);
void zapper_fire(Game *g);
void zapper_stop(Game *g);
/* `collie`: true if a shot or the Superzapper hits o this tick. */
bool shot_hits(Game *g, const Object *o);
/* `mcollie`: the bullet touching o, left alive; NULL if none. */
Object *bullet_touching(Game *g, const Object *o);
/* `checlane`: the claw is grounded or not, in this lane at this depth. */
bool claw_touched_by(const Game *g, const Object *o, int lane);
/* `checlane_only`: the claw is on the web in o's lane, at any depth. */
bool claw_in_lane(const Game *g, const Object *o);

/* enemies.c */
void enemy_spawn(Game *g, int kind); /* index into the original `inits` */
void enemy_tick(Game *g, Object *o);
void enemy_shot_tick(Game *g, Object *o);
void enemy_kill(Game *g, Object *o); /* `killme`: starts the ring explosion */

/* warp.c */
void warp_start(Game *g);                         /* for the level about to begin */
bool warp_tick(Game *g, unsigned buttons);        /* false once the zone is over */
int warp_x(const Warp *w), warp_y(const Warp *w); /* the camera, in gate coordinates */
Gate warp_course_gate(const Warp *w, int ahead);  /* a gate still to come; may be GATE_NONE */
int warp_track_offset(const Warp *w);             /* angle from the glider to the track below it */

/* effects.c */
void powerup_tick(Game *g, Object *o);
void powerup_add_from(Game *g, Object *o);
void effect_ring(Object *o);
void effect_sphere(Object *o);
void effect_bonus(Game *g, Object *o); /* `blowmeaway`: 250, 500 or 750 */
void effect_reward(Game *g, Look look);
void effect_tick(Game *g, Object *o);

#endif
