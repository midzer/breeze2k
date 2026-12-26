/* Feeds the picture back into itself, zoomed, turned and dimmed: the original's
 * "melt-o-vision" and the backdrop of the ring zone.
 *
 * The window is copied into a texture, which needs no framebuffer objects and
 * so works on the oldest drivers. */
#ifndef BREEZE_FEEDBACK_H
#define BREEZE_FEEDBACK_H

#include <stdbool.h>
#include <stdint.h>

bool feedback_init(void);
void feedback_shutdown(void);
/* Keeps what has been drawn to the window so far. */
void feedback_capture(void);
/* Fills the window with the kept picture, enlarged about its centre, turned by
 * `angle` (256 per turn) and `light` (-1 to 1) brighter. */
void feedback_draw(float zoom_x, float zoom_y, float angle, float light);
/* One step of the picture dissolving. Returns true on the first call, when the
 * caller must draw the picture and capture it. `tick` tells frames that need no
 * step apart; `spin` is per tick, as is `fade`, in 255ths. */
bool feedback_melt(uint32_t tick, float spin, float fade);
void feedback_melt_end(void); /* the next melt starts with a new picture */

#endif
