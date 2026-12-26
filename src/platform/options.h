#ifndef BREEZE_OPTIONS_H
#define BREEZE_OPTIONS_H

#include <stdbool.h>

typedef struct {
    int width, height;
    bool fullscreen;
    bool vsync;
    bool stats;             /* log frame times once per second */
    const char *screenshot; /* write a PPM after `ticks` ticks, then exit */
    int ticks;              /* exit after this many ticks; 0 runs until closed */
    int level;              /* to practise, from 1; 0 shows the welcome screen */
    int difficulty;         /* see Difficulty; -1 leaves it as saved */
    bool warp;              /* start in the bonus zone before it */
    const char *replay;     /* play back recorded input */
    const char *record;
} Options;

/* Returns -1 to continue, or a process exit code. */
int options_parse(Options *o, int argc, char **argv);

#endif
