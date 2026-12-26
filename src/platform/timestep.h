/* Turns uneven display frames into whole 60 Hz simulation ticks. */
#ifndef BREEZE_TIMESTEP_H
#define BREEZE_TIMESTEP_H

enum { TICK_RATE = 60, MAX_TICKS_PER_FRAME = 4 };

typedef struct {
    double pending; /* ticks owed, fractional */
} Timestep;

/* Returns how many ticks to run after `seconds` have passed. */
int timestep_advance(Timestep *t, double seconds);

#endif
