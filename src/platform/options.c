#include "platform/options.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char HELP[] =
    "Usage: breeze2k [options]\n"
    "  --size WxH          window size (default 960x600)\n"
    "  --fullscreen        start in fullscreen\n"
    "  --no-vsync          do not wait for the display\n"
    "  --stats             log frame times every second\n"
    "  --level N           practise from this level (1-99); scores do not count\n"
    "  --difficulty N      1 easy, 2 normal, 3 hard\n"
    "  --warp              start in the bonus zone before that level\n"
    "  --record FILE       save the player's input\n"
    "  --replay FILE       play back saved input\n"
    "  --ticks N           exit after N simulation ticks\n"
    "  --screenshot FILE   save a PPM image after --ticks, then exit\n"
    "  --help              show this text\n";

int options_parse(Options *o, int argc, char **argv) {
    *o = (Options){.width = 960, .height = 600, .vsync = true, .difficulty = -1};
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(arg, "--help")) {
            fputs(HELP, stdout);
            return 0;
        } else if (!strcmp(arg, "--fullscreen")) {
            o->fullscreen = true;
        } else if (!strcmp(arg, "--no-vsync")) {
            o->vsync = false;
        } else if (!strcmp(arg, "--stats")) {
            o->stats = true;
        } else if (!strcmp(arg, "--warp")) {
            o->warp = true;
        } else if (!strcmp(arg, "--size") && value &&
                   sscanf(value, "%dx%d", &o->width, &o->height) == 2 && o->width > 0 &&
                   o->height > 0) {
            i++;
        } else if (!strcmp(arg, "--ticks") && value && atoi(value) > 0) {
            o->ticks = atoi(value);
            i++;
        } else if (!strcmp(arg, "--level") && value && atoi(value) > 0 && atoi(value) <= 99) {
            o->level = atoi(value);
            i++;
        } else if (!strcmp(arg, "--difficulty") && value && strlen(value) == 1 && *value >= '1' &&
                   *value <= '3') {
            o->difficulty = *value - '1';
            i++;
        } else if (!strcmp(arg, "--record") && value) {
            o->record = value;
            i++;
        } else if (!strcmp(arg, "--replay") && value) {
            o->replay = value;
            i++;
        } else if (!strcmp(arg, "--screenshot") && value) {
            o->screenshot = value;
            i++;
        } else {
            fprintf(stderr, "Unknown option or bad value: %s\n%s", arg, HELP);
            return 2;
        }
    }
    if (o->screenshot && !o->ticks) o->ticks = 1;
    return -1;
}
