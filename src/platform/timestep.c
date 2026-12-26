#include "platform/timestep.h"

int timestep_advance(Timestep *t, double seconds) {
    double ticks = seconds * TICK_RATE;
    /* Displays near 60 Hz get exactly one tick per frame. Without this, timer
     * jitter would alternate between no tick and two, which shows as judder. */
    if (ticks > 0.97 && ticks < 1.03) ticks = 1;
    t->pending += ticks;
    /* After a long stall, slow down rather than try to catch up. */
    if (t->pending > MAX_TICKS_PER_FRAME) t->pending = MAX_TICKS_PER_FRAME;
    int run = (int)(t->pending + 1e-6);
    t->pending -= run;
    if (t->pending < 0) t->pending = 0;
    return run;
}
