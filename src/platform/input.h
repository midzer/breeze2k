/* Keyboard and game controllers. */
#ifndef BREEZE_INPUT_H
#define BREEZE_INPUT_H

#include "front/front.h"

#include <SDL.h>

/* The game buttons held right now. */
unsigned input_buttons(void);
/* Follows controllers coming and going, and turns presses into menu steps.
 * While `typing`, letter keys are not among them. */
Nav input_nav(const SDL_Event *event, bool typing);
void input_shutdown(void);

#endif
