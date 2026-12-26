#include "platform/replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char MAGIC[4] = {'B', 'R', 'Z', '2'};
enum { HEADER = 6, MAX_HELD = 255 };

bool replay_load(Replay *r, const char *path) {
    *r = (Replay){0};
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) == 0 && (r->size = ftell(f)) >= HEADER && fseek(f, 0, SEEK_SET) == 0)
        r->data = malloc((size_t)r->size);
    bool ok = r->data && fread(r->data, 1, (size_t)r->size, f) == (size_t)r->size &&
              memcmp(r->data, MAGIC, sizeof MAGIC) == 0 && r->data[4] < 99 &&
              (r->data[5] & 127) < 3;
    fclose(f);
    if (!ok) {
        replay_free(r);
        return false;
    }
    r->level = r->data[4];
    r->difficulty = r->data[5] & 127;
    r->warp = r->data[5] & 128;
    r->position = HEADER;
    return true;
}

void replay_free(Replay *r) {
    free(r->data);
    *r = (Replay){0};
}

bool replay_next(Replay *r, unsigned *buttons) {
    while (!r->held) {
        if (r->position + 2 > r->size) return false;
        r->buttons = r->data[r->position];
        r->held = r->data[r->position + 1];
        r->position += 2;
    }
    *buttons = r->buttons;
    r->held--;
    return true;
}

bool recorder_open(Recorder *r, const char *path, int level, int difficulty, bool warp) {
    *r = (Recorder){0};
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    r->file = f;
    return fwrite(MAGIC, 1, sizeof MAGIC, f) == sizeof MAGIC && fputc(level, f) != EOF &&
           fputc(warp ? difficulty | 128 : difficulty, f) != EOF;
}

static void write_pair(Recorder *r) {
    if (!r->held) return;
    fputc((int)r->buttons, r->file);
    fputc(r->held, r->file);
    r->held = 0;
}

void recorder_add(Recorder *r, unsigned buttons) {
    if (!r->file) return;
    if (buttons != r->buttons || r->held == MAX_HELD) write_pair(r);
    r->buttons = buttons;
    r->held++;
}

bool recorder_close(Recorder *r) {
    if (!r->file) return true;
    write_pair(r);
    bool ok = !ferror((FILE *)r->file);
    ok = fclose(r->file) == 0 && ok;
    r->file = NULL;
    return ok;
}
