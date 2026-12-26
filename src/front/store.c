#include "front/store.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { FREE_STARTS = 14, FIRST_KEY_LEVEL = 17 }; /* counting from 0 */

void store_defaults(Store *s) {
    static const ScoreEntry TABLE[SCORES_KEPT] = {
        /* `defaults` */
        {"yak", 500000}, {"ewe", 400000}, {"cow", 300000}, {"gnu", 200000}, {"ox ", 100000},
        {"elk", 90000},  {"doe", 80000},  {"moo", 70000},  {"baa", 60000},  {"fur", 50000}};
    memset(s, 0, sizeof *s);
    s->difficulty = NORMAL;
    s->effects = s->music = VOLUME_STEPS;
    s->player = -1;
    for (int i = 0; i < DIFFICULTY_COUNT; i++) memcpy(s->scores[i], TABLE, sizeof TABLE);
}

/* File ------------------------------------------------------------------ */

/* Initials may hold spaces, which the file shows as underscores. */
static void read_initials(char *to, const char *from) {
    memset(to, ' ', INITIALS);
    to[INITIALS] = 0;
    for (int i = 0; i < INITIALS && from[i]; i++)
        if (isalnum((unsigned char)from[i]) || strchr(".!-", from[i]))
            to[i] = (char)tolower((unsigned char)from[i]);
}

static const char *write_initials(char *to, const char *from) {
    for (int i = 0; i < INITIALS; i++) to[i] = from[i] == ' ' || !from[i] ? '_' : from[i];
    to[INITIALS] = 0;
    return to;
}

static int limit(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static void read_line(Store *s, const char *line, int scores_read[]) {
    char name[16], text[16];
    unsigned score;
    int value, level[DIFFICULTY_COUNT];
    if (sscanf(line, "score %d %15s %u", &value, text, &score) == 3) {
        if (value < 0 || value >= DIFFICULTY_COUNT || scores_read[value] >= SCORES_KEPT) return;
        ScoreEntry *table = s->scores[value];
        if (!scores_read[value]) memset(table, 0, sizeof s->scores[value]);
        int place = scores_read[value]++;
        for (; place > 0 && table[place - 1].score < score; place--)
            table[place] = table[place - 1];
        table[place].score = score;
        read_initials(table[place].initials, text);
    } else if (sscanf(line, "key %15s %d %d %d", text, &level[0], &level[1], &level[2]) == 4) {
        for (int i = 0; i < KEYS_KEPT; i++) {
            if (s->keys[i].initials[0]) continue;
            read_initials(s->keys[i].initials, text);
            for (int d = 0; d < DIFFICULTY_COUNT; d++)
                s->keys[i].level[d] = (uint8_t)(limit(level[d], 0, LEVELS - 1) & ~1);
            break;
        }
    } else if (sscanf(line, "%15s %d", name, &value) == 2) {
        if (!strcmp(name, "difficulty")) s->difficulty = (Difficulty)limit(value, EASY, HARD);
        if (!strcmp(name, "effects")) s->effects = limit(value, 0, VOLUME_STEPS);
        if (!strcmp(name, "music")) s->music = limit(value, 0, VOLUME_STEPS);
        if (!strcmp(name, "fullscreen")) s->fullscreen = value != 0;
        if (!strcmp(name, "low_detail")) s->low_detail = value != 0;
        if (!strcmp(name, "player")) s->player = limit(value, -1, KEYS_KEPT - 1);
    }
}

bool store_load(Store *s, const char *path) {
    store_defaults(s);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[96];
    int scores_read[DIFFICULTY_COUNT] = {0};
    while (fgets(line, sizeof line, f)) read_line(s, line, scores_read);
    fclose(f);
    if (s->player >= 0 && !s->keys[s->player].initials[0]) s->player = -1;
    return true;
}

bool store_save(const Store *s, const char *path) {
    /* A crash halfway through must not cost the player their scores. */
    char temporary[1024], text[INITIALS + 1];
    if (snprintf(temporary, sizeof temporary, "%s.new", path) >= (int)sizeof temporary)
        return false;
    FILE *f = fopen(temporary, "w");
    if (!f) return false;
    fprintf(f, "difficulty %d\neffects %d\nmusic %d\nfullscreen %d\nlow_detail %d\nplayer %d\n",
            (int)s->difficulty, s->effects, s->music, s->fullscreen, s->low_detail, s->player);
    for (int d = 0; d < DIFFICULTY_COUNT; d++)
        for (int i = 0; i < SCORES_KEPT; i++)
            fprintf(f, "score %d %s %u\n", d, write_initials(text, s->scores[d][i].initials),
                    (unsigned)s->scores[d][i].score);
    for (int i = 0; i < KEYS_KEPT; i++) {
        const PlayerKey *k = &s->keys[i];
        if (k->initials[0])
            fprintf(f, "key %s %d %d %d\n", write_initials(text, k->initials), k->level[EASY],
                    k->level[NORMAL], k->level[HARD]);
    }
    bool ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    if (ok) remove(path); /* rename does not replace files there */
#endif
    return ok && rename(temporary, path) == 0;
}

/* Scores and Keys ------------------------------------------------------- */

int store_rank(const Store *s, uint32_t score) {
    for (int i = 0; i < SCORES_KEPT && score; i++)
        if (score >= s->scores[s->difficulty][i].score) return i;
    return -1;
}

void store_add_score(Store *s, uint32_t score, const char *initials) {
    int rank = store_rank(s, score);
    if (rank < 0) return;
    ScoreEntry *table = s->scores[s->difficulty];
    memmove(table + rank + 1, table + rank, (size_t)(SCORES_KEPT - 1 - rank) * sizeof *table);
    table[rank].score = score;
    read_initials(table[rank].initials, initials);
}

static int key_level(int level) { return level < FIRST_KEY_LEVEL ? 0 : (level - 1) & ~1; }

/* The slot for these initials: theirs, a free one, or that of the lowest Key
 * below `level`. NULL stands for new initials. */
static int key_slot(const Store *s, int level, const char *initials) {
    int lowest = -1, lowest_level = level;
    for (int i = 0; initials && i < KEYS_KEPT; i++)
        if (!strcmp(s->keys[i].initials, initials)) return i;
    for (int i = 0; i < KEYS_KEPT; i++) {
        if (!s->keys[i].initials[0]) return i;
        if (s->keys[i].level[s->difficulty] < lowest_level) {
            lowest_level = s->keys[i].level[s->difficulty];
            lowest = i;
        }
    }
    return lowest;
}

bool store_earns_key(const Store *s, int level) {
    int earned = key_level(level);
    if (!earned) return false;
    if (s->player >= 0) return s->keys[s->player].level[s->difficulty] < earned;
    return key_slot(s, earned, NULL) >= 0;
}

void store_add_key(Store *s, int level, const char *initials) {
    char clean[INITIALS + 1];
    read_initials(clean, initials);
    int earned = key_level(level), slot = earned ? key_slot(s, earned, clean) : -1;
    if (slot < 0) return;
    PlayerKey *k = &s->keys[slot];
    if (strcmp(k->initials, clean)) {
        memset(k, 0, sizeof *k);
        memcpy(k->initials, clean, sizeof clean);
    }
    if (k->level[s->difficulty] < earned) k->level[s->difficulty] = (uint8_t)earned;
    s->player = slot;
}

int store_last_start(const Store *s) {
    int level = s->player < 0 ? 0 : s->keys[s->player].level[s->difficulty];
    return level > FREE_STARTS ? level : FREE_STARTS;
}
