/* What only the browser version needs. The page itself is in web/. */
#ifndef BREEZE_WEB_H
#define BREEZE_WEB_H

#include "front/front.h"

/* Files vanish with the page, so the settings are kept in the browser's local
 * storage too. If the browser refuses, they last until the page is closed. */
void web_restore_file(const char *path);
void web_keep_file(const char *path);

/* The game stops by itself while its tab is hidden; this silences it as well. */
void web_watch_visibility(void);

/* The whole page fills the screen, not only the canvas, or the touch keys would
 * vanish. The player can leave at any time without asking the game. */
bool web_is_fullscreen(void);
void web_set_fullscreen(bool on);

/* The touch keys of web/touch.js. Call web_touch_buttons once per tick: a tap
 * counts even if the finger has already gone. Call web_touch_nav until it
 * returns NAV_NONE. While `plays`, only the pause key counts as navigation. */
unsigned web_touch_buttons(void);
Nav web_touch_nav(bool plays);

#endif
